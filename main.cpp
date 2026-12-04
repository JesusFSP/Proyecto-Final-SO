#include <iostream>
#include <iomanip>
#include <vector>
#include <fstream>
#include <thread>
#include <chrono>
#include "CuentaBancaria.h"
#include "AuditorArchivo.h"
#include "GestorTransacciones.h"

/**
 * Prueba especifica de conservacion de masa monetaria (solo transferencias concurrentes
 * entre cuentas). En un sistema sincronizado correctamente, la suma total de dinero
 * del banco antes y despues de N mil transferencias debe permanecer exactamente igual.
 */
void ejecutarPruebaConservacionMasa(std::vector<std::shared_ptr<CuentaBancaria>>& cuentas,
                                   const std::string& modo, int numHilos, int transferenciasPorHilo) {
    std::vector<double> base;
    double sumaInicial = 0.0;
    for (const auto& c : cuentas) {
        base.push_back(c->getSaldo());
        sumaInicial += c->getSaldo();
    }

    std::counting_semaphore<8> sem(4);
    auto t0 = std::chrono::high_resolution_clock::now();

    std::vector<std::thread> pool;
    for (int i = 0; i < numHilos; ++i) {
        pool.emplace_back([&, i]() {
            for (int k = 0; k < transferenciasPorHilo; ++k) {
                size_t orig = (i + k) % cuentas.size();
                size_t dest = (orig + 1) % cuentas.size();
                double monto = 15.0;

                if (modo == "SIN_SINCRONIZACION") {
                    if (cuentas[orig]->retirarSinSincronizacion(monto)) {
                        cuentas[dest]->depositarSinSincronizacion(monto);
                    }
                } else if (modo == "MUTEX") {
                    if (cuentas[orig]->retirarConMutex(monto)) {
                        cuentas[dest]->depositarConMutex(monto);
                    }
                } else if (modo == "SEMAFORO_MUTEX") {
                    sem.acquire();
                    if (cuentas[orig]->retirarConMutex(monto)) {
                        cuentas[dest]->depositarConMutex(monto);
                    }
                    sem.release();
                } else if (modo == "MONITOR") {
                    if (cuentas[orig]->retirarConMonitor(monto, 2)) {
                        cuentas[dest]->depositarConMutex(monto);
                    }
                } else if (modo == "ATOMICO") {
                    if (cuentas[orig]->retirarAtomico(monto)) {
                        cuentas[dest]->depositarAtomico(monto);
                    }
                }
            }
        });
    }
    for (auto& th : pool) th.join();
    auto t1 = std::chrono::high_resolution_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    double sumaFinal = 0.0;
    for (const auto& c : cuentas) {
        sumaFinal += (modo == "ATOMICO") ? c->getSaldoAtomico() : c->getSaldo();
    }
    double error = sumaFinal - sumaInicial;

    std::cout << std::left << std::setw(22) << modo
              << std::right << std::setw(12) << std::fixed << std::setprecision(2) << ms << " ms"
              << std::setw(16) << sumaInicial
              << std::setw(16) << sumaFinal
              << std::setw(14) << error
              << "   " << (std::abs(error) < 0.01 ? "[INTEGRO]" : "[CORRUPTO - RACE CONDITION]")
              << "\n";

    for (size_t idx = 0; idx < cuentas.size(); ++idx) {
        cuentas[idx]->reiniciarSaldo(base[idx]);
    }
}

int main() {
    std::cout << "===================================================================================\n";
    std::cout << "  UNSA - EPIS | SISTEMAS OPERATIVOS (2026-B) | TRABAJO FINAL DE SINCRONIZACION\n";
    std::cout << "  Estudiante: Silva Pino Jesus Francisco\n";
    std::cout << "  Problema: Cuentas Bancarias - Retiros y Transferencias Simultaneas (C++20)\n";
    std::cout << "===================================================================================\n\n";

    // Limpiar archivo de resumen previo
    std::ofstream limpiar("resultados_saldos.csv", std::ios::trunc);
    limpiar << "Mecanismo,Cuenta_ID,Titular,Saldo_Final\n";
    limpiar.close();

    auto cuentas = AuditorArchivo::cargarCuentasCSV("cuentas_iniciales.csv");
    if (cuentas.empty()) {
        std::cerr << "No se cargaron cuentas. Verifique 'cuentas_iniciales.csv'.\n";
        return 1;
    }

    std::cout << "[1] Cuentas cargadas desde 'cuentas_iniciales.csv': " << cuentas.size() << " cuentas.\n";
    std::cout << "[2] Ejecutando benchmark de conservacion de masa monetaria (16 hilos x 1,500 ops)...\n\n";

    std::cout << std::left << std::setw(22) << "Mecanismo"
              << std::right << std::setw(15) << "Tiempo (ms)"
              << std::setw(16) << "Masa Inicial"
              << std::setw(16) << "Masa Final"
              << std::setw(14) << "Discrepancia"
              << "   Estado\n";
    std::cout << std::string(95, '-') << "\n";

    std::vector<std::string> modos = {
        "SIN_SINCRONIZACION",
        "MUTEX",
        "SEMAFORO_MUTEX",
        "MONITOR",
        "ATOMICO"
    };

    for (const auto& m : modos) {
        ejecutarPruebaConservacionMasa(cuentas, m, 16, 1500);
    }

    std::cout << "\n[3] Ejecutando simulacion mixta con persistencia de auditoria en 'auditoria_transacciones.csv'...\n";
    AuditorArchivo auditor("auditoria_transacciones.csv");
    GestorTransacciones gestor(cuentas, auditor);
    for (const auto& m : modos) {
        gestor.ejecutarSimulacion(m, 8, 500);
    }

    std::cout << "[OK] Simulacion completada. Archivos generados: 'auditoria_transacciones.csv' y 'resultados_saldos.csv'.\n";
    return 0;
}
