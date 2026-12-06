#include "AuditorArchivo.hpp"
#include "CuentaBancaria.hpp"
#include "GestorTransacciones.hpp"

#include <cassert>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>

using namespace sim_banco;

void probarMecanismoConsistente(MecanismoSincronizacion mec, const std::string& nombre) {
    std::cout << "[TEST] Probando consistencia con " << nombre << "... ";
    const int numHilos = 8;
    const int opsPorHilo = 200;
    const int64_t saldoInicial = 5000;
    const int64_t monto = 10;

    CuentaBancaria cuenta(saldoInicial, mec, numHilos, 3);
    std::vector<std::thread> hilos;

    for (int i = 1; i <= numHilos; ++i) {
        hilos.emplace_back([&cuenta, i, opsPorHilo, monto]() {
            for (int k = 0; k < opsPorHilo; ++k) {
                if (k % 2 == 0) {
                    cuenta.depositar(i, monto, 0);
                } else {
                    cuenta.retirar(i, monto, 0, 50);
                }
            }
        });
    }

    for (auto& t : hilos) {
        t.join();
    }

    assert(cuenta.obtenerSaldoReal() == cuenta.obtenerSaldoTeorico());
    assert(cuenta.obtenerSaldoReal() == saldoInicial);
    std::cout << "OK (Saldo: $" << cuenta.obtenerSaldoReal() << ")\n";
}

void probarGestorYAuditor() {
    std::cout << "[TEST] Probando GestorTransacciones y AuditorArchivo CSV... ";
    auto cuenta = std::make_shared<CuentaBancaria>(2000, MecanismoSincronizacion::MUTEX, 4, 2);
    auto auditor = std::make_shared<AuditorArchivo>("datos/test_auditoria.csv");
    GestorTransacciones gestor(cuenta, auditor);

    ConfiguracionSimulacion cfg;
    cfg.mecanismo = MecanismoSincronizacion::ATOMIC;
    cfg.numHilos = 4;
    cfg.saldoInicial = 2000;
    cfg.montoOperacion = 50;
    cfg.operacionesPorHilo = 25;
    cfg.retardoMs = 0;

    gestor.iniciar(cfg);
    gestor.esperarFinalizacion();

    assert(cuenta->obtenerSaldoReal() == cuenta->obtenerSaldoTeorico());
    assert(cuenta->obtenerTotalIntentos() == 100);
    auto logs = auditor->obtenerUltimosRegistros(10);
    assert(!logs.empty());
    std::cout << "OK (Intentos: " << cuenta->obtenerTotalIntentos() << ")\n";
}

int main() {
    std::cout << "=== Ejecutando Suite de Pruebas de Sincronización ===\n";
    probarMecanismoConsistente(MecanismoSincronizacion::MUTEX, "std::mutex");
    probarMecanismoConsistente(MecanismoSincronizacion::CONDITION_VARIABLE, "std::condition_variable");
    probarMecanismoConsistente(MecanismoSincronizacion::ATOMIC, "std::atomic");
    probarMecanismoConsistente(MecanismoSincronizacion::SEMAPHORE, "std::counting_semaphore");
    probarGestorYAuditor();
    std::cout << "=== Todas las pruebas finalizaron exitosamente ===\n";
    return 0;
}
