#include "GestorTransacciones.hpp"

#include <algorithm>
#include <random>

namespace sim_banco {

GestorTransacciones::GestorTransacciones(std::shared_ptr<CuentaBancaria> cuenta,
                                         std::shared_ptr<AuditorArchivo> auditor)
    : cuenta_(std::move(cuenta)),
      auditor_(std::move(auditor)) {}

GestorTransacciones::~GestorTransacciones() {
    detener();
}

void GestorTransacciones::iniciar(const ConfiguracionSimulacion& config) {
    detener();

    config_ = config;
    config_.numHilos = std::clamp(config_.numHilos, 1, 32);
    config_.permisosSemaforo = std::clamp(config_.permisosSemaforo, 1, 16);
    config_.montoOperacion = std::max<int64_t>(1, config_.montoOperacion);
    config_.retardoMs = std::clamp(config_.retardoMs, 0, 2000);

    retardoMs_.store(config_.retardoMs, std::memory_order_relaxed);
    cancelar_.store(false, std::memory_order_release);
    pausada_.store(false, std::memory_order_release);
    hilosActivos_.store(config_.numHilos, std::memory_order_relaxed);

    cuenta_->reiniciar(config_.saldoInicial,
                       config_.mecanismo,
                       config_.numHilos,
                       config_.permisosSemaforo);
    auditor_->reiniciarArchivo();

    inicioTiempo_ = std::chrono::steady_clock::now();
    enEjecucion_.store(true, std::memory_order_release);

    trabajadores_.clear();
    trabajadores_.reserve(static_cast<size_t>(config_.numHilos));
    for (int i = 1; i <= config_.numHilos; ++i) {
        trabajadores_.emplace_back(&GestorTransacciones::ejecutarTrabajador, this, i);
    }
}

void GestorTransacciones::pausar() {
    if (enEjecucion_.load(std::memory_order_acquire)) {
        pausada_.store(true, std::memory_order_release);
    }
}

void GestorTransacciones::reanudar() {
    pausada_.store(false, std::memory_order_release);
    cvPausa_.notify_all();
}

void GestorTransacciones::detener() {
    cancelar_.store(true, std::memory_order_release);
    pausada_.store(false, std::memory_order_release);
    cvPausa_.notify_all();
    if (cuenta_) {
        cuenta_->detener();
    }
    for (auto& t : trabajadores_) {
        if (t.joinable()) {
            t.join();
        }
    }
    trabajadores_.clear();
    if (enEjecucion_.exchange(false, std::memory_order_acq_rel)) {
        finTiempo_ = std::chrono::steady_clock::now();
    }
}

void GestorTransacciones::esperarFinalizacion() {
    for (auto& t : trabajadores_) {
        if (t.joinable()) {
            t.join();
        }
    }
    trabajadores_.clear();
    if (enEjecucion_.exchange(false, std::memory_order_acq_rel)) {
        finTiempo_ = std::chrono::steady_clock::now();
    }
}

void GestorTransacciones::ajustarRetardoMs(int retardoMs) {
    retardoMs_.store(std::clamp(retardoMs, 0, 2000), std::memory_order_relaxed);
}

int GestorTransacciones::obtenerRetardoMs() const {
    return retardoMs_.load(std::memory_order_relaxed);
}

bool GestorTransacciones::estaEnEjecucion() const {
    return enEjecucion_.load(std::memory_order_acquire) &&
           hilosActivos_.load(std::memory_order_acquire) > 0;
}

bool GestorTransacciones::estaPausada() const {
    return pausada_.load(std::memory_order_acquire);
}

double GestorTransacciones::obtenerTiempoTranscurridoSeg() const {
    auto fin = estaEnEjecucion() ? std::chrono::steady_clock::now() : finTiempo_;
    if (inicioTiempo_.time_since_epoch().count() == 0) return 0.0;
    double seg = std::chrono::duration<double>(fin - inicioTiempo_).count();
    return std::max(0.0, seg);
}

double GestorTransacciones::obtenerThroughputOpsSeg() const {
    double seg = obtenerTiempoTranscurridoSeg();
    if (seg <= 0.001) return 0.0;
    uint64_t ops = cuenta_->obtenerTotalIntentos();
    return static_cast<double>(ops) / seg;
}

ConfiguracionSimulacion GestorTransacciones::obtenerConfiguracion() const {
    return config_;
}

void GestorTransacciones::ejecutarTrabajador(int hiloId) {
    std::mt19937 rng(static_cast<uint32_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count() + hiloId * 997));
    std::uniform_int_distribution<int> distTipo(0, 1); // 50% depósito, 50% retiro

    const std::string mecStr = mecanismoToString(config_.mecanismo);
    int iteracion = 0;

    while (!cancelar_.load(std::memory_order_acquire)) {
        if (config_.operacionesPorHilo > 0 && iteracion >= config_.operacionesPorHilo) {
            break;
        }

        // Control de pausa cooperativo
        if (pausada_.load(std::memory_order_acquire)) {
            cuenta_->actualizarEstadoHilo(hiloId, EstadoHilo::PAUSADO);
            std::unique_lock<std::mutex> lock(mtxPausa_);
            cvPausa_.wait(lock, [this]() {
                return !pausada_.load(std::memory_order_acquire) ||
                       cancelar_.load(std::memory_order_acquire);
            });
            if (cancelar_.load(std::memory_order_acquire)) break;
        }

        int retardoActual = retardoMs_.load(std::memory_order_relaxed);
        // Retardo dentro de la sección crítica proporcional al slider visual (hasta 25 ms)
        int retardoCriticoUs = std::min(retardoActual * 250, 25000);

        bool esDeposito = (distTipo(rng) == 0);
        // En modo condition_variable, alternamos hilos consumidores y productores
        if (config_.mecanismo == MecanismoSincronizacion::CONDITION_VARIABLE) {
            esDeposito = (hiloId % 2 == 1) ? (iteracion % 3 != 0) : (iteracion % 3 == 0);
        }

        bool exito = false;
        if (esDeposito) {
            exito = cuenta_->depositar(hiloId, config_.montoOperacion, retardoCriticoUs);
            auditor_->registrarTransaccion(hiloId, mecStr, "DEPOSITO",
                                           config_.montoOperacion, exito,
                                           cuenta_->obtenerSaldoReal());
        } else {
            exito = cuenta_->retirar(hiloId, config_.montoOperacion, retardoCriticoUs, 150);
            auditor_->registrarTransaccion(hiloId, mecStr, "RETIRO",
                                           config_.montoOperacion, exito,
                                           cuenta_->obtenerSaldoReal());
        }

        ++iteracion;

        if (retardoActual > 0 && !cancelar_.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(retardoActual));
        }
    }

    cuenta_->actualizarEstadoHilo(hiloId, EstadoHilo::FINALIZADO);
    int restantes = hilosActivos_.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (restantes == 0) {
        finTiempo_ = std::chrono::steady_clock::now();
        enEjecucion_.store(false, std::memory_order_release);
    }
}

} // namespace sim_banco
