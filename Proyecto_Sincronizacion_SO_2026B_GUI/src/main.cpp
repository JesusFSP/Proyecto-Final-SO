#include "AuditorArchivo.hpp"
#include "CuentaBancaria.hpp"
#include "GestorTransacciones.hpp"
#include "PanelSimulacion.hpp"
#include "ServidorWeb.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

namespace {
std::atomic<bool> gSalir{false};

void manejarSenal(int) {
    gSalir.store(true, std::memory_order_release);
}
} // namespace

int main(int argc, char* argv[]) {
    int puerto = 8080;
    if (argc >= 2) {
        puerto = std::atoi(argv[1]);
        if (puerto <= 0 || puerto > 65535) puerto = 8080;
    }

    std::signal(SIGINT, manejarSenal);
    std::signal(SIGTERM, manejarSenal);

    auto cuenta = std::make_shared<sim_banco::CuentaBancaria>(
        1000, sim_banco::MecanismoSincronizacion::MUTEX, 8, 2);
    auto auditor = std::make_shared<sim_banco::AuditorArchivo>("datos/auditoria_transacciones.csv");
    auto gestor = std::make_shared<sim_banco::GestorTransacciones>(cuenta, auditor);
    sim_banco::PanelSimulacion panel(cuenta, gestor);

    sim_banco::ServidorWeb servidor(puerto, "web", cuenta, auditor, gestor);
    if (!servidor.iniciar()) {
        std::cerr << "No se pudo iniciar el servidor web en el puerto " << puerto << ".\n";
        return 1;
    }

    panel.mostrarBannerServidor(puerto);

    // Hilo lector de Enter en consola para salida limpia
    std::thread hiloConsola([]() {
        std::string linea;
        if (std::getline(std::cin, linea)) {
            gSalir.store(true, std::memory_order_release);
        }
    });
    hiloConsola.detach();

    while (!gSalir.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }

    std::cout << "\nCerrando simulación y servidor web...\n";
    gestor->detener();
    servidor.detener();
    panel.mostrarResumenConsola();

    return 0;
}
