#include "PanelSimulacion.hpp"

#include <iomanip>
#include <iostream>

namespace sim_banco {

PanelSimulacion::PanelSimulacion(std::shared_ptr<CuentaBancaria> cuenta,
                                 std::shared_ptr<GestorTransacciones> gestor)
    : cuenta_(std::move(cuenta)),
      gestor_(std::move(gestor)) {}

void PanelSimulacion::mostrarBannerServidor(int puerto) const {
    std::cout << "===================================================================\n";
    std::cout << "  SIMULADOR DE CONCURRENCIA Y SINCRONIZACIÓN BANCARIA (C++)\n";
    std::cout << "===================================================================\n";
    std::cout << "  Interfaz Gráfica Web en tiempo real disponible en:\n";
    std::cout << "  >>>  http://localhost:" << puerto << "  <<<\n";
    std::cout << "-------------------------------------------------------------------\n";
    std::cout << "  Controles desde la Web: Mecanismo, Hilos, Semáforo, Velocidad\n";
    std::cout << "  Presiona ENTER en esta terminal para finalizar el servidor.\n";
    std::cout << "===================================================================\n";
}

void PanelSimulacion::mostrarResumenConsola() const {
    std::cout << "\n[Resumen Final de Telemetría]\n";
    std::cout << "  Mecanismo      : " << mecanismoToString(cuenta_->obtenerMecanismo()) << "\n";
    std::cout << "  Saldo Real     : $" << cuenta_->obtenerSaldoReal() << "\n";
    std::cout << "  Saldo Teórico  : $" << cuenta_->obtenerSaldoTeorico() << "\n";
    std::cout << "  Ops Exitosas   : " << cuenta_->obtenerOpsExitosas() << "\n";
    std::cout << "  Ops Rechazadas : " << cuenta_->obtenerOpsRechazadas() << "\n";
    std::cout << "  Throughput     : " << std::fixed << std::setprecision(2)
              << gestor_->obtenerThroughputOpsSeg() << " ops/seg\n";
}

} // namespace sim_banco
