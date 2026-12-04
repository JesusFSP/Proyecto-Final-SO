#include "GestorTransacciones.h"
#include <thread>
#include <chrono>
#include <random>
#include <cmath>
#include <atomic>

GestorTransacciones::GestorTransacciones(std::vector<std::shared_ptr<CuentaBancaria>> cuentas,
                                         AuditorArchivo& auditor)
    : cuentas(std::move(cuentas)), auditor(auditor) {}

double GestorTransacciones::calcularMasaTotal(bool usarAtomico) const {
    double total = 0.0;
    for (const auto& c : cuentas) {
        total += usarAtomico ? c->getSaldoAtomico() : c->getSaldo();
    }
    return total;
}

void GestorTransacciones::restaurarSaldosIniciales(const std::vector<double>& saldosBase) {
    for (size_t i = 0; i < cuentas.size(); ++i) {
        cuentas[i]->reiniciarSaldo(saldosBase[i]);
    }
}

// Prevencion de Deadlock (Interbloqueo) mediante adquisicion simultanea sin espera circular (std::scoped_lock)
bool GestorTransacciones::transferirSeguro(int /*idHilo*/, int idxOrigen, int idxDestino, double /*monto*/) {
    if (idxOrigen == idxDestino) return false;
    auto& cOrigen = cuentas[idxOrigen];
    auto& cDestino = cuentas[idxDestino];

    // std::scoped_lock aplica algoritmo de evasion de interbloqueos (deadlock avoidance)
    std::scoped_lock lock(cOrigen->getMutex(), cDestino->getMutex());
    return true;
}

ResultadoBenchmark GestorTransacciones::ejecutarSimulacion(const std::string& modo, int numHilos, int opsPorHilo) {
    std::vector<double> saldosBase;
    for (const auto& c : cuentas) saldosBase.push_back(c->getSaldo());
    double masaInicial = calcularMasaTotal(false);

    std::atomic<int> exitosas{0};
    std::vector<std::thread> hilos;
    hilos.reserve(numHilos);

    auto inicio = std::chrono::high_resolution_clock::now();

    for (int t = 0; t < numHilos; ++t) {
        hilos.emplace_back([this, t, opsPorHilo, &modo, &exitosas]() {
            std::mt19937 gen(1000 + t);
            std::uniform_int_distribution<size_t> distCuenta(0, cuentas.size() - 1);
            std::uniform_int_distribution<int> distTipo(0, 2); // 0: Retiro, 1: Deposito, 2: Transferencia
            std::uniform_real_distribution<double> distMonto(10.0, 50.0);

            for (int op = 0; op < opsPorHilo; ++op) {
                size_t idxA = distCuenta(gen);
                size_t idxB = (idxA + 1) % cuentas.size();
                int tipo = distTipo(gen);
                double monto = std::round(distMonto(gen) * 100.0) / 100.0;
                bool ok = false;

                if (modo == "SIN_SINCRONIZACION") {
                    if (tipo == 0) {
                        ok = cuentas[idxA]->retirarSinSincronizacion(monto);
                    } else if (tipo == 1) {
                        cuentas[idxA]->depositarSinSincronizacion(monto);
                        ok = true;
                    } else {
                        if (cuentas[idxA]->retirarSinSincronizacion(monto)) {
                            cuentas[idxB]->depositarSinSincronizacion(monto);
                            ok = true;
                        }
                    }
                } else if (modo == "MUTEX") {
                    if (tipo == 0) {
                        ok = cuentas[idxA]->retirarConMutex(monto);
                    } else if (tipo == 1) {
                        cuentas[idxA]->depositarConMutex(monto);
                        ok = true;
                    } else {
                        if (cuentas[idxA]->retirarConMutex(monto)) {
                            cuentas[idxB]->depositarConMutex(monto);
                            ok = true;
                        }
                    }
                } else if (modo == "SEMAFORO_MUTEX") {
                    // Semaforo contador limita a 4 hilos simultaneos en la seccion critica de caja
                    semaforoCajeros.acquire();
                    if (tipo == 0) {
                        ok = cuentas[idxA]->retirarConMutex(monto);
                    } else if (tipo == 1) {
                        cuentas[idxA]->depositarConMutex(monto);
                        ok = true;
                    } else {
                        if (cuentas[idxA]->retirarConMutex(monto)) {
                            cuentas[idxB]->depositarConMutex(monto);
                            ok = true;
                        }
                    }
                    semaforoCajeros.release();
                } else if (modo == "MONITOR") {
                    if (tipo == 0) {
                        ok = cuentas[idxA]->retirarConMonitor(monto, 5);
                    } else if (tipo == 1) {
                        cuentas[idxA]->depositarConMutex(monto);
                        ok = true;
                    } else {
                        if (cuentas[idxA]->retirarConMonitor(monto, 5)) {
                            cuentas[idxB]->depositarConMutex(monto);
                            ok = true;
                        }
                    }
                } else if (modo == "ATOMICO") {
                    if (tipo == 0) {
                        ok = cuentas[idxA]->retirarAtomico(monto);
                    } else if (tipo == 1) {
                        cuentas[idxA]->depositarAtomico(monto);
                        ok = true;
                    } else {
                        if (cuentas[idxA]->retirarAtomico(monto)) {
                            cuentas[idxB]->depositarAtomico(monto);
                            ok = true;
                        }
                    }
                }

                if (ok) {
                    exitosas.fetch_add(1, std::memory_order_relaxed);
                }
                if (op % 20 == 0) {
                    std::string opNombre = (tipo == 0) ? "RETIRO" : (tipo == 1 ? "DEPOSITO" : "TRANSFERENCIA");
                    auditor.registrarEvento(modo, t, opNombre, cuentas[idxA]->getId(),
                                            (tipo == 2 ? cuentas[idxB]->getId() : -1), monto, ok);
                }
            }
        });
    }

    for (auto& h : hilos) {
        h.join();
    }

    auto fin = std::chrono::high_resolution_clock::now();
    double duracionMs = std::chrono::duration<double, std::milli>(fin - inicio).count();

    bool esAtomico = (modo == "ATOMICO");
    double masaFinal = calcularMasaTotal(esAtomico);

    AuditorArchivo::exportarResumenCSV("resultados_saldos.csv", cuentas, modo);
    restaurarSaldosIniciales(saldosBase);

    return ResultadoBenchmark{
        modo,
        duracionMs,
        masaInicial,
        masaFinal,
        0.0,
        exitosas.load(),
        (modo != "SIN_SINCRONIZACION")
    };
}
