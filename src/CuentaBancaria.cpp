#include "CuentaBancaria.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

namespace sim_banco {

std::string mecanismoToString(MecanismoSincronizacion mec) {
    switch (mec) {
        case MecanismoSincronizacion::SIN_SINCRONIZACION: return "Sin Sincronización (Race Condition)";
        case MecanismoSincronizacion::MUTEX: return "std::mutex";
        case MecanismoSincronizacion::CONDITION_VARIABLE: return "std::condition_variable";
        case MecanismoSincronizacion::ATOMIC: return "std::atomic (CAS)";
        case MecanismoSincronizacion::SEMAPHORE: return "std::counting_semaphore";
    }
    return "Desconocido";
}

MecanismoSincronizacion stringToMecanismo(const std::string& str) {
    if (str == "sin_sincronizacion" || str == "0" || str == "none") {
        return MecanismoSincronizacion::SIN_SINCRONIZACION;
    }
    if (str == "mutex" || str == "1") {
        return MecanismoSincronizacion::MUTEX;
    }
    if (str == "condition_variable" || str == "cv" || str == "2") {
        return MecanismoSincronizacion::CONDITION_VARIABLE;
    }
    if (str == "atomic" || str == "3") {
        return MecanismoSincronizacion::ATOMIC;
    }
    if (str == "semaphore" || str == "semaforo" || str == "4") {
        return MecanismoSincronizacion::SEMAPHORE;
    }
    return MecanismoSincronizacion::MUTEX;
}

std::string estadoHiloToString(EstadoHilo estado) {
    switch (estado) {
        case EstadoHilo::INACTIVO: return "INACTIVO";
        case EstadoHilo::EJECUTANDO_CRITICA: return "EJECUTANDO_CRITICA";
        case EstadoHilo::BLOQUEADO_MUTEX: return "BLOQUEADO_MUTEX";
        case EstadoHilo::ESPERANDO_CV: return "ESPERANDO_CV";
        case EstadoHilo::ESPERANDO_SEMAFORO: return "ESPERANDO_SEMAFORO";
        case EstadoHilo::PAUSADO: return "PAUSADO";
        case EstadoHilo::FINALIZADO: return "FINALIZADO";
    }
    return "INACTIVO";
}

CuentaBancaria::CuentaBancaria(int64_t saldoInicial,
                               MecanismoSincronizacion mecanismo,
                               int numHilos,
                               int permisosSemaforo)
    : mecanismo_(mecanismo),
      numHilos_(std::max(1, numHilos)),
      permisosSemaforo_(std::clamp(permisosSemaforo, 1, 64)),
      saldo_(saldoInicial),
      saldoAtomico_(saldoInicial),
      saldoTeorico_(saldoInicial),
      semaforo_(std::clamp(permisosSemaforo, 1, 64)) {
    hilos_.resize(static_cast<size_t>(numHilos_));
    for (int i = 0; i < numHilos_; ++i) {
        hilos_[static_cast<size_t>(i)].id = i + 1;
    }
    historial_.push_back({0, saldoInicial, saldoInicial});
}

void CuentaBancaria::reiniciar(int64_t saldoInicial,
                               MecanismoSincronizacion mecanismo,
                               int numHilos,
                               int permisosSemaforo) {
    detenida_.store(true, std::memory_order_release);
    std::lock_guard<std::mutex> lock(mtx_);
    std::lock_guard<std::mutex> lockTel(mtxTelemetria_);

    mecanismo_ = mecanismo;
    numHilos_ = std::max(1, numHilos);
    int nuevoPermiso = std::clamp(permisosSemaforo, 1, 64);

    // Reajustar contador del semáforo al valor deseado
    while (semaforo_.try_acquire()) {}
    semaforo_.release(nuevoPermiso);
    permisosSemaforo_ = nuevoPermiso;

    saldo_ = saldoInicial;
    saldoAtomico_.store(saldoInicial, std::memory_order_relaxed);
    saldoTeorico_.store(saldoInicial, std::memory_order_relaxed);

    opsExitosas_.store(0, std::memory_order_relaxed);
    opsRechazadas_.store(0, std::memory_order_relaxed);
    totalIntentos_.store(0, std::memory_order_relaxed);
    cajerosActivos_.store(0, std::memory_order_relaxed);
    detenida_.store(false, std::memory_order_release);

    hilos_.clear();
    hilos_.resize(static_cast<size_t>(numHilos_));
    for (int i = 0; i < numHilos_; ++i) {
        hilos_[static_cast<size_t>(i)].id = i + 1;
    }

    historial_.clear();
    historial_.push_back({0, saldoInicial, saldoInicial});
}

void CuentaBancaria::detener() {
    detenida_.store(true, std::memory_order_release);
    cvSaldo_.notify_all();
}

bool CuentaBancaria::estaDetenida() const {
    return detenida_.load(std::memory_order_acquire);
}

void CuentaBancaria::actualizarEstadoHilo(int hiloId, EstadoHilo estado,
                                          const std::string& op, int64_t monto,
                                          bool incCompletada, bool incRechazada) {
    if (hiloId < 1 || hiloId > numHilos_) return;
    std::lock_guard<std::mutex> lock(mtxTelemetria_);
    auto& h = hilos_[static_cast<size_t>(hiloId - 1)];
    h.estado = estado;
    if (!op.empty()) {
        h.ultimaOperacion = op;
        h.montoUltimaOp = monto;
    }
    if (incCompletada) h.opsCompletadas++;
    if (incRechazada) h.opsRechazadas++;
}

void CuentaBancaria::registrarPuntoHistorial(int64_t saldoReal, int64_t saldoTeorico) {
    uint64_t seq = opsExitosas_.load(std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(mtxTelemetria_);
    if (historial_.size() >= 250) {
        historial_.erase(historial_.begin());
    }
    historial_.push_back({seq, saldoReal, saldoTeorico});
}

bool CuentaBancaria::depositar(int hiloId, int64_t monto, int retardoCriticoUs) {
    if (monto <= 0 || estaDetenida()) return false;
    totalIntentos_.fetch_add(1, std::memory_order_relaxed);

    int64_t saldoActualSnapshot = 0;

    switch (mecanismo_) {
        case MecanismoSincronizacion::SIN_SINCRONIZACION: {
            actualizarEstadoHilo(hiloId, EstadoHilo::EJECUTANDO_CRITICA, "DEPOSITO", monto);
            // Lectura-modificación-escritura NO atómica para evidenciar race conditions
            int64_t temp = saldo_;
            if (retardoCriticoUs > 0) {
                std::this_thread::sleep_for(std::chrono::microseconds(retardoCriticoUs));
            } else {
                std::this_thread::yield();
            }
            saldo_ = temp + monto;
            saldoActualSnapshot = saldo_;
            break;
        }

        case MecanismoSincronizacion::MUTEX: {
            actualizarEstadoHilo(hiloId, EstadoHilo::BLOQUEADO_MUTEX, "DEPOSITO", monto);
            {
                std::lock_guard<std::mutex> lock(mtx_);
                actualizarEstadoHilo(hiloId, EstadoHilo::EJECUTANDO_CRITICA, "DEPOSITO", monto);
                if (retardoCriticoUs > 0) {
                    std::this_thread::sleep_for(std::chrono::microseconds(retardoCriticoUs));
                }
                saldo_ += monto;
                saldoActualSnapshot = saldo_;
            }
            break;
        }

        case MecanismoSincronizacion::CONDITION_VARIABLE: {
            actualizarEstadoHilo(hiloId, EstadoHilo::BLOQUEADO_MUTEX, "DEPOSITO", monto);
            {
                std::lock_guard<std::mutex> lock(mtx_);
                actualizarEstadoHilo(hiloId, EstadoHilo::EJECUTANDO_CRITICA, "DEPOSITO", monto);
                if (retardoCriticoUs > 0) {
                    std::this_thread::sleep_for(std::chrono::microseconds(retardoCriticoUs));
                }
                saldo_ += monto;
                saldoActualSnapshot = saldo_;
            }
            cvSaldo_.notify_all();
            break;
        }

        case MecanismoSincronizacion::ATOMIC: {
            actualizarEstadoHilo(hiloId, EstadoHilo::EJECUTANDO_CRITICA, "DEPOSITO", monto);
            if (retardoCriticoUs > 0) {
                std::this_thread::sleep_for(std::chrono::microseconds(retardoCriticoUs));
            }
            saldoActualSnapshot = saldoAtomico_.fetch_add(monto, std::memory_order_seq_cst) + monto;
            break;
        }

        case MecanismoSincronizacion::SEMAPHORE: {
            actualizarEstadoHilo(hiloId, EstadoHilo::ESPERANDO_SEMAFORO, "DEPOSITO", monto);
            semaforo_.acquire();
            cajerosActivos_.fetch_add(1, std::memory_order_relaxed);
            actualizarEstadoHilo(hiloId, EstadoHilo::EJECUTANDO_CRITICA, "DEPOSITO", monto);
            if (retardoCriticoUs > 0) {
                std::this_thread::sleep_for(std::chrono::microseconds(retardoCriticoUs));
            }
            {
                std::lock_guard<std::mutex> lock(mtxSemaforoSaldo_);
                saldo_ += monto;
                saldoActualSnapshot = saldo_;
            }
            cajerosActivos_.fetch_sub(1, std::memory_order_relaxed);
            semaforo_.release();
            break;
        }
    }

    int64_t teorico = saldoTeorico_.fetch_add(monto, std::memory_order_relaxed) + monto;
    opsExitosas_.fetch_add(1, std::memory_order_relaxed);
    actualizarEstadoHilo(hiloId, EstadoHilo::INACTIVO, "DEPOSITO", monto, true, false);
    registrarPuntoHistorial(saldoActualSnapshot, teorico);
    return true;
}

bool CuentaBancaria::retirar(int hiloId, int64_t monto, int retardoCriticoUs, int timeoutCvMs) {
    if (monto <= 0 || estaDetenida()) return false;
    totalIntentos_.fetch_add(1, std::memory_order_relaxed);

    bool exito = false;
    int64_t saldoActualSnapshot = 0;

    switch (mecanismo_) {
        case MecanismoSincronizacion::SIN_SINCRONIZACION: {
            actualizarEstadoHilo(hiloId, EstadoHilo::EJECUTANDO_CRITICA, "RETIRO", monto);
            int64_t temp = saldo_;
            if (temp >= monto) {
                if (retardoCriticoUs > 0) {
                    std::this_thread::sleep_for(std::chrono::microseconds(retardoCriticoUs));
                } else {
                    std::this_thread::yield();
                }
                saldo_ = temp - monto;
                exito = true;
            }
            saldoActualSnapshot = saldo_;
            break;
        }

        case MecanismoSincronizacion::MUTEX: {
            actualizarEstadoHilo(hiloId, EstadoHilo::BLOQUEADO_MUTEX, "RETIRO", monto);
            {
                std::lock_guard<std::mutex> lock(mtx_);
                actualizarEstadoHilo(hiloId, EstadoHilo::EJECUTANDO_CRITICA, "RETIRO", monto);
                if (retardoCriticoUs > 0) {
                    std::this_thread::sleep_for(std::chrono::microseconds(retardoCriticoUs));
                }
                if (saldo_ >= monto) {
                    saldo_ -= monto;
                    exito = true;
                }
                saldoActualSnapshot = saldo_;
            }
            break;
        }

        case MecanismoSincronizacion::CONDITION_VARIABLE: {
            actualizarEstadoHilo(hiloId, EstadoHilo::BLOQUEADO_MUTEX, "RETIRO", monto);
            {
                std::unique_lock<std::mutex> lock(mtx_);
                if (saldo_ < monto && !estaDetenida()) {
                    actualizarEstadoHilo(hiloId, EstadoHilo::ESPERANDO_CV, "RETIRO", monto);
                    cvSaldo_.wait_for(lock, std::chrono::milliseconds(timeoutCvMs), [this, monto]() {
                        return saldo_ >= monto || detenida_.load(std::memory_order_acquire);
                    });
                }
                actualizarEstadoHilo(hiloId, EstadoHilo::EJECUTANDO_CRITICA, "RETIRO", monto);
                if (retardoCriticoUs > 0) {
                    std::this_thread::sleep_for(std::chrono::microseconds(retardoCriticoUs));
                }
                if (saldo_ >= monto && !estaDetenida()) {
                    saldo_ -= monto;
                    exito = true;
                }
                saldoActualSnapshot = saldo_;
            }
            break;
        }

        case MecanismoSincronizacion::ATOMIC: {
            actualizarEstadoHilo(hiloId, EstadoHilo::EJECUTANDO_CRITICA, "RETIRO", monto);
            if (retardoCriticoUs > 0) {
                std::this_thread::sleep_for(std::chrono::microseconds(retardoCriticoUs));
            }
            int64_t esperado = saldoAtomico_.load(std::memory_order_seq_cst);
            while (esperado >= monto) {
                if (saldoAtomico_.compare_exchange_weak(
                        esperado, esperado - monto,
                        std::memory_order_seq_cst, std::memory_order_seq_cst)) {
                    exito = true;
                    saldoActualSnapshot = esperado - monto;
                    break;
                }
            }
            if (!exito) {
                saldoActualSnapshot = esperado;
            }
            break;
        }

        case MecanismoSincronizacion::SEMAPHORE: {
            actualizarEstadoHilo(hiloId, EstadoHilo::ESPERANDO_SEMAFORO, "RETIRO", monto);
            semaforo_.acquire();
            cajerosActivos_.fetch_add(1, std::memory_order_relaxed);
            actualizarEstadoHilo(hiloId, EstadoHilo::EJECUTANDO_CRITICA, "RETIRO", monto);
            if (retardoCriticoUs > 0) {
                std::this_thread::sleep_for(std::chrono::microseconds(retardoCriticoUs));
            }
            {
                std::lock_guard<std::mutex> lock(mtxSemaforoSaldo_);
                if (saldo_ >= monto) {
                    saldo_ -= monto;
                    exito = true;
                }
                saldoActualSnapshot = saldo_;
            }
            cajerosActivos_.fetch_sub(1, std::memory_order_relaxed);
            semaforo_.release();
            break;
        }
    }

    if (exito) {
        int64_t teorico = saldoTeorico_.fetch_sub(monto, std::memory_order_relaxed) - monto;
        opsExitosas_.fetch_add(1, std::memory_order_relaxed);
        actualizarEstadoHilo(hiloId, EstadoHilo::INACTIVO, "RETIRO", monto, true, false);
        registrarPuntoHistorial(saldoActualSnapshot, teorico);
    } else {
        opsRechazadas_.fetch_add(1, std::memory_order_relaxed);
        actualizarEstadoHilo(hiloId, EstadoHilo::INACTIVO, "RETIRO (RECH)", monto, false, true);
    }

    return exito;
}

int64_t CuentaBancaria::obtenerSaldoReal() const {
    if (mecanismo_ == MecanismoSincronizacion::ATOMIC) {
        return saldoAtomico_.load(std::memory_order_seq_cst);
    }
    if (mecanismo_ == MecanismoSincronizacion::SIN_SINCRONIZACION) {
        // Lectura directa sin bloquear para evitar el efecto observador
        return saldo_;
    }
    std::lock_guard<std::mutex> lock(mtx_);
    return saldo_;
}

int64_t CuentaBancaria::obtenerSaldoTeorico() const {
    return saldoTeorico_.load(std::memory_order_relaxed);
}

uint64_t CuentaBancaria::obtenerOpsExitosas() const {
    return opsExitosas_.load(std::memory_order_relaxed);
}

uint64_t CuentaBancaria::obtenerOpsRechazadas() const {
    return opsRechazadas_.load(std::memory_order_relaxed);
}

uint64_t CuentaBancaria::obtenerTotalIntentos() const {
    return totalIntentos_.load(std::memory_order_relaxed);
}

int CuentaBancaria::obtenerCajerosActivos() const {
    return cajerosActivos_.load(std::memory_order_relaxed);
}

int CuentaBancaria::obtenerPermisosSemaforo() const {
    return permisosSemaforo_;
}

MecanismoSincronizacion CuentaBancaria::obtenerMecanismo() const {
    return mecanismo_;
}

std::vector<InfoHilo> CuentaBancaria::obtenerSnapshotHilos() const {
    std::lock_guard<std::mutex> lock(mtxTelemetria_);
    return hilos_;
}

std::vector<PuntoHistorial> CuentaBancaria::obtenerHistorialSaldo() const {
    std::lock_guard<std::mutex> lock(mtxTelemetria_);
    return historial_;
}

} // namespace sim_banco
