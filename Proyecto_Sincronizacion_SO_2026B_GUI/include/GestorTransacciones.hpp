#pragma once

#include "AuditorArchivo.hpp"
#include "CuentaBancaria.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace sim_banco {

struct ConfiguracionSimulacion {
    MecanismoSincronizacion mecanismo{MecanismoSincronizacion::MUTEX};
    int numHilos{8};
    int permisosSemaforo{2};
    int64_t saldoInicial{1000};
    int64_t montoOperacion{100};
    int operacionesPorHilo{50}; // 0 = continuo hasta detener
    int retardoMs{80};          // Velocidad visualizable
};

class GestorTransacciones {
public:
    GestorTransacciones(std::shared_ptr<CuentaBancaria> cuenta,
                        std::shared_ptr<AuditorArchivo> auditor);
    ~GestorTransacciones();

    void iniciar(const ConfiguracionSimulacion& config);
    void pausar();
    void reanudar();
    void detener();
    void esperarFinalizacion();

    void ajustarRetardoMs(int retardoMs);
    int obtenerRetardoMs() const;

    bool estaEnEjecucion() const;
    bool estaPausada() const;
    double obtenerTiempoTranscurridoSeg() const;
    double obtenerThroughputOpsSeg() const;
    ConfiguracionSimulacion obtenerConfiguracion() const;

private:
    void ejecutarTrabajador(int hiloId);

    std::shared_ptr<CuentaBancaria> cuenta_;
    std::shared_ptr<AuditorArchivo> auditor_;

    ConfiguracionSimulacion config_;
    std::vector<std::thread> trabajadores_;

    std::atomic<bool> enEjecucion_{false};
    std::atomic<bool> pausada_{false};
    std::atomic<bool> cancelar_{false};
    std::atomic<int> retardoMs_{80};
    std::atomic<int> hilosActivos_{0};

    std::mutex mtxPausa_;
    std::condition_variable cvPausa_;

    std::chrono::steady_clock::time_point inicioTiempo_;
    std::chrono::steady_clock::time_point finTiempo_;
};

} // namespace sim_banco
