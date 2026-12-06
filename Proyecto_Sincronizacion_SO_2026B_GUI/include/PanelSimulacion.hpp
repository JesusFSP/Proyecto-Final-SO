#pragma once

#include "CuentaBancaria.hpp"
#include "GestorTransacciones.hpp"

#include <memory>

namespace sim_banco {

class PanelSimulacion {
public:
    PanelSimulacion(std::shared_ptr<CuentaBancaria> cuenta,
                    std::shared_ptr<GestorTransacciones> gestor);

    void mostrarBannerServidor(int puerto) const;
    void mostrarResumenConsola() const;

private:
    std::shared_ptr<CuentaBancaria> cuenta_;
    std::shared_ptr<GestorTransacciones> gestor_;
};

} // namespace sim_banco
