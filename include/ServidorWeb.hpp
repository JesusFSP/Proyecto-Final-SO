#pragma once

#include "AuditorArchivo.hpp"
#include "CuentaBancaria.hpp"
#include "GestorTransacciones.hpp"

#include <atomic>
#include <memory>
#include <string>
#include <thread>

namespace sim_banco {

class ServidorWeb {
public:
    ServidorWeb(int puerto,
                const std::string& directorioWeb,
                std::shared_ptr<CuentaBancaria> cuenta,
                std::shared_ptr<AuditorArchivo> auditor,
                std::shared_ptr<GestorTransacciones> gestor);
    ~ServidorWeb();

    bool iniciar();
    void detener();
    int obtenerPuerto() const;

private:
    void bucleAceptacion();
    void manejarCliente(int clienteFd);

    std::string construirJsonEstado() const;
    std::string construirRespuestaHttp(int codigo,
                                       const std::string& estadoTexto,
                                       const std::string& contentType,
                                       const std::string& cuerpo,
                                       const std::string& headersExtra = "") const;
    std::string detectarMimeType(const std::string& ruta) const;
    std::string leerArchivoWeb(const std::string& rutaRelativa) const;
    std::string extraerParametroJsonString(const std::string& body, const std::string& clave, const std::string& def) const;
    int64_t extraerParametroJsonInt(const std::string& body, const std::string& clave, int64_t def) const;
    static std::string escaparJson(const std::string& s);

    int puerto_;
    std::string directorioWeb_;
    std::shared_ptr<CuentaBancaria> cuenta_;
    std::shared_ptr<AuditorArchivo> auditor_;
    std::shared_ptr<GestorTransacciones> gestor_;

    int serverFd_{-1};
    std::atomic<bool> activo_{false};
    std::thread hiloServidor_;
};

} // namespace sim_banco
