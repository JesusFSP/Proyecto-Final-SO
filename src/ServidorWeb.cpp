#include "ServidorWeb.hpp"

#include <arpa/inet.h>
#include <csignal>
#include <cstring>
#include <fstream>
#include <iostream>
#include <netinet/in.h>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>

namespace sim_banco {

ServidorWeb::ServidorWeb(int puerto,
                         const std::string& directorioWeb,
                         std::shared_ptr<CuentaBancaria> cuenta,
                         std::shared_ptr<AuditorArchivo> auditor,
                         std::shared_ptr<GestorTransacciones> gestor)
    : puerto_(puerto),
      directorioWeb_(directorioWeb),
      cuenta_(std::move(cuenta)),
      auditor_(std::move(auditor)),
      gestor_(std::move(gestor)) {}

ServidorWeb::~ServidorWeb() {
    detener();
}

bool ServidorWeb::iniciar() {
    if (activo_.load()) return true;

#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN);
#endif

    serverFd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (serverFd_ < 0) {
        std::cerr << "[Error] No se pudo crear el socket TCP.\n";
        return false;
    }

    int opt = 1;
    setsockopt(serverFd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(static_cast<uint16_t>(puerto_));

    if (bind(serverFd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        std::cerr << "[Error] El puerto " << puerto_ << " está ocupado o no disponible.\n";
        close(serverFd_);
        serverFd_ = -1;
        return false;
    }

    if (listen(serverFd_, 32) < 0) {
        std::cerr << "[Error] Falló listen() en el socket.\n";
        close(serverFd_);
        serverFd_ = -1;
        return false;
    }

    activo_.store(true);
    hiloServidor_ = std::thread(&ServidorWeb::bucleAceptacion, this);
    return true;
}

void ServidorWeb::detener() {
    if (!activo_.exchange(false)) return;
    if (serverFd_ >= 0) {
        shutdown(serverFd_, SHUT_RDWR);
        close(serverFd_);
        serverFd_ = -1;
    }
    if (hiloServidor_.joinable()) {
        hiloServidor_.join();
    }
}

int ServidorWeb::obtenerPuerto() const {
    return puerto_;
}

void ServidorWeb::bucleAceptacion() {
    while (activo_.load()) {
        sockaddr_in clientAddr{};
        socklen_t clientLen = sizeof(clientAddr);
        int clientFd = accept(serverFd_, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);
        if (clientFd < 0) {
            if (!activo_.load()) break;
            continue;
        }
        std::thread(&ServidorWeb::manejarCliente, this, clientFd).detach();
    }
}

void ServidorWeb::manejarCliente(int clienteFd) {
    std::string request;
    char buffer[4096];
    ssize_t bytesLeidos = recv(clienteFd, buffer, sizeof(buffer) - 1, 0);
    if (bytesLeidos <= 0) {
        close(clienteFd);
        return;
    }
    buffer[bytesLeidos] = '\0';
    request.append(buffer, static_cast<size_t>(bytesLeidos));

    // Leer cuerpo completo si hay Content-Length
    size_t headerEnd = request.find("\r\n\r\n");
    if (headerEnd != std::string::npos) {
        std::string headers = request.substr(0, headerEnd);
        size_t clPos = headers.find("Content-Length:");
        if (clPos == std::string::npos) clPos = headers.find("content-length:");
        if (clPos != std::string::npos) {
            size_t lineEnd = headers.find("\r\n", clPos);
            std::string clVal = headers.substr(clPos + 15, lineEnd - (clPos + 15));
            size_t contentLength = static_cast<size_t>(std::stoul(clVal));
            size_t bodyRecibido = request.size() - (headerEnd + 4);
            while (bodyRecibido < contentLength) {
                ssize_t n = recv(clienteFd, buffer, sizeof(buffer) - 1, 0);
                if (n <= 0) break;
                request.append(buffer, static_cast<size_t>(n));
                bodyRecibido += static_cast<size_t>(n);
            }
        }
    }

    std::istringstream reqStream(request);
    std::string metodo, ruta, version;
    reqStream >> metodo >> ruta >> version;

    std::string body;
    if (headerEnd != std::string::npos) {
        body = request.substr(headerEnd + 4);
    }

    // Quitar query string si existe
    size_t qPos = ruta.find('?');
    if (qPos != std::string::npos) {
        ruta = ruta.substr(0, qPos);
    }

    std::string respuesta;

    if (metodo == "OPTIONS") {
        respuesta = construirRespuestaHttp(204, "No Content", "text/plain", "");
    } else if (metodo == "GET" && ruta == "/api/estado") {
        respuesta = construirRespuestaHttp(200, "OK", "application/json; charset=utf-8", construirJsonEstado());
    } else if (metodo == "POST" && ruta == "/api/iniciar") {
        ConfiguracionSimulacion cfg;
        cfg.mecanismo = stringToMecanismo(extraerParametroJsonString(body, "mecanismo", "mutex"));
        cfg.numHilos = static_cast<int>(extraerParametroJsonInt(body, "numHilos", 8));
        cfg.permisosSemaforo = static_cast<int>(extraerParametroJsonInt(body, "permisosSemaforo", 2));
        cfg.saldoInicial = extraerParametroJsonInt(body, "saldoInicial", 1000);
        cfg.montoOperacion = extraerParametroJsonInt(body, "montoOperacion", 100);
        cfg.operacionesPorHilo = static_cast<int>(extraerParametroJsonInt(body, "operacionesPorHilo", 60));
        cfg.retardoMs = static_cast<int>(extraerParametroJsonInt(body, "retardoMs", 80));

        gestor_->iniciar(cfg);
        respuesta = construirRespuestaHttp(200, "OK", "application/json; charset=utf-8",
                                           R"({"ok":true,"mensaje":"Simulación iniciada"})");
    } else if (metodo == "POST" && ruta == "/api/pausar") {
        gestor_->pausar();
        respuesta = construirRespuestaHttp(200, "OK", "application/json; charset=utf-8",
                                           R"({"ok":true,"mensaje":"Simulación pausada"})");
    } else if (metodo == "POST" && ruta == "/api/reanudar") {
        gestor_->reanudar();
        respuesta = construirRespuestaHttp(200, "OK", "application/json; charset=utf-8",
                                           R"({"ok":true,"mensaje":"Simulación reanudada"})");
    } else if (metodo == "POST" && ruta == "/api/detener") {
        gestor_->detener();
        respuesta = construirRespuestaHttp(200, "OK", "application/json; charset=utf-8",
                                           R"({"ok":true,"mensaje":"Simulación detenida"})");
    } else if (metodo == "POST" && ruta == "/api/velocidad") {
        int retardo = static_cast<int>(extraerParametroJsonInt(body, "retardoMs", 80));
        gestor_->ajustarRetardoMs(retardo);
        respuesta = construirRespuestaHttp(200, "OK", "application/json; charset=utf-8",
                                           R"({"ok":true})");
    } else if (metodo == "GET" && ruta == "/api/csv") {
        std::string csv = auditor_->leerContenidoCompletoCsv();
        respuesta = construirRespuestaHttp(
            200, "OK", "text/csv; charset=utf-8", csv,
            "Content-Disposition: attachment; filename=\"auditoria_transacciones.csv\"\r\n");
    } else if (metodo == "GET") {
        std::string archivo = (ruta == "/") ? "/index.html" : ruta;
        // Prevenir path traversal
        if (archivo.find("..") != std::string::npos) {
            respuesta = construirRespuestaHttp(403, "Forbidden", "text/plain", "Acceso denegado");
        } else {
            std::string contenido = leerArchivoWeb(archivo);
            if (contenido.empty()) {
                respuesta = construirRespuestaHttp(404, "Not Found", "text/plain; charset=utf-8", "Recurso no encontrado");
            } else {
                respuesta = construirRespuestaHttp(200, "OK", detectarMimeType(archivo), contenido);
            }
        }
    } else {
        respuesta = construirRespuestaHttp(405, "Method Not Allowed", "text/plain", "Método no permitido");
    }

    send(clienteFd, respuesta.data(), respuesta.size(), 0);
    close(clienteFd);
}

std::string ServidorWeb::construirJsonEstado() const {
    int64_t saldoReal = cuenta_->obtenerSaldoReal();
    int64_t saldoTeorico = cuenta_->obtenerSaldoTeorico();
    int64_t discrepancia = saldoReal - saldoTeorico;

    auto hilos = cuenta_->obtenerSnapshotHilos();
    auto historial = cuenta_->obtenerHistorialSaldo();
    auto logs = auditor_->obtenerUltimosRegistros(15);

    std::ostringstream json;
    json << "{\n";
    json << "  \"enEjecucion\": " << (gestor_->estaEnEjecucion() ? "true" : "false") << ",\n";
    json << "  \"pausada\": " << (gestor_->estaPausada() ? "true" : "false") << ",\n";
    json << "  \"mecanismo\": \"" << escaparJson(mecanismoToString(cuenta_->obtenerMecanismo())) << "\",\n";
    json << "  \"saldoReal\": " << saldoReal << ",\n";
    json << "  \"saldoTeorico\": " << saldoTeorico << ",\n";
    json << "  \"discrepancia\": " << discrepancia << ",\n";
    json << "  \"opsExitosas\": " << cuenta_->obtenerOpsExitosas() << ",\n";
    json << "  \"opsRechazadas\": " << cuenta_->obtenerOpsRechazadas() << ",\n";
    json << "  \"totalIntentos\": " << cuenta_->obtenerTotalIntentos() << ",\n";
    json << "  \"cajerosActivos\": " << cuenta_->obtenerCajerosActivos() << ",\n";
    json << "  \"permisosSemaforo\": " << cuenta_->obtenerPermisosSemaforo() << ",\n";
    json << "  \"retardoMs\": " << gestor_->obtenerRetardoMs() << ",\n";
    json << "  \"tiempoSeg\": " << gestor_->obtenerTiempoTranscurridoSeg() << ",\n";
    json << "  \"throughput\": " << gestor_->obtenerThroughputOpsSeg() << ",\n";

    json << "  \"hilos\": [\n";
    for (size_t i = 0; i < hilos.size(); ++i) {
        const auto& h = hilos[i];
        json << "    {\"id\":" << h.id
             << ",\"estado\":\"" << estadoHiloToString(h.estado) << "\""
             << ",\"ultimaOp\":\"" << escaparJson(h.ultimaOperacion) << "\""
             << ",\"monto\":" << h.montoUltimaOp
             << ",\"completadas\":" << h.opsCompletadas
             << ",\"rechazadas\":" << h.opsRechazadas << "}";
        if (i + 1 < hilos.size()) json << ",";
        json << "\n";
    }
    json << "  ],\n";

    json << "  \"historial\": [\n";
    for (size_t i = 0; i < historial.size(); ++i) {
        const auto& p = historial[i];
        json << "    {\"seq\":" << p.operacionSeq
             << ",\"real\":" << p.saldoReal
             << ",\"teorico\":" << p.saldoTeorico << "}";
        if (i + 1 < historial.size()) json << ",";
        json << "\n";
    }
    json << "  ],\n";

    json << "  \"logs\": [\n";
    for (size_t i = 0; i < logs.size(); ++i) {
        const auto& r = logs[i];
        json << "    {\"id\":" << r.id
             << ",\"ts\":\"" << escaparJson(r.timestamp) << "\""
             << ",\"hiloId\":" << r.hiloId
             << ",\"op\":\"" << escaparJson(r.tipoOperacion) << "\""
             << ",\"monto\":" << r.monto
             << ",\"exito\":" << (r.exito ? "true" : "false")
             << ",\"saldo\":" << r.saldoResultante << "}";
        if (i + 1 < logs.size()) json << ",";
        json << "\n";
    }
    json << "  ]\n";
    json << "}";
    return json.str();
}

std::string ServidorWeb::construirRespuestaHttp(int codigo,
                                                const std::string& estadoTexto,
                                                const std::string& contentType,
                                                const std::string& cuerpo,
                                                const std::string& headersExtra) const {
    std::ostringstream ss;
    ss << "HTTP/1.1 " << codigo << " " << estadoTexto << "\r\n";
    ss << "Content-Type: " << contentType << "\r\n";
    ss << "Content-Length: " << cuerpo.size() << "\r\n";
    ss << "Access-Control-Allow-Origin: *\r\n";
    ss << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
    ss << "Access-Control-Allow-Headers: Content-Type\r\n";
    ss << "Cache-Control: no-store\r\n";
    ss << "Connection: close\r\n";
    if (!headersExtra.empty()) {
        ss << headersExtra;
    }
    ss << "\r\n";
    ss << cuerpo;
    return ss.str();
}

std::string ServidorWeb::detectarMimeType(const std::string& ruta) const {
    if (ruta.ends_with(".html")) return "text/html; charset=utf-8";
    if (ruta.ends_with(".css")) return "text/css; charset=utf-8";
    if (ruta.ends_with(".js")) return "application/javascript; charset=utf-8";
    if (ruta.ends_with(".json")) return "application/json; charset=utf-8";
    if (ruta.ends_with(".svg")) return "image/svg+xml";
    return "application/octet-stream";
}

std::string ServidorWeb::leerArchivoWeb(const std::string& rutaRelativa) const {
    std::string rutaCompleta = directorioWeb_ + rutaRelativa;
    std::ifstream file(rutaCompleta, std::ios::binary);
    if (!file.is_open()) return "";
    std::ostringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

std::string ServidorWeb::extraerParametroJsonString(const std::string& body,
                                                    const std::string& clave,
                                                    const std::string& def) const {
    std::string patron = "\"" + clave + "\"";
    size_t pos = body.find(patron);
    if (pos == std::string::npos) return def;
    pos = body.find(':', pos + patron.size());
    if (pos == std::string::npos) return def;
    size_t q1 = body.find('"', pos + 1);
    if (q1 == std::string::npos) return def;
    size_t q2 = body.find('"', q1 + 1);
    if (q2 == std::string::npos) return def;
    return body.substr(q1 + 1, q2 - (q1 + 1));
}

int64_t ServidorWeb::extraerParametroJsonInt(const std::string& body,
                                             const std::string& clave,
                                             int64_t def) const {
    std::string patron = "\"" + clave + "\"";
    size_t pos = body.find(patron);
    if (pos == std::string::npos) return def;
    pos = body.find(':', pos + patron.size());
    if (pos == std::string::npos) return def;
    size_t start = body.find_first_of("-0123456789", pos + 1);
    if (start == std::string::npos) return def;
    size_t end = body.find_first_not_of("0123456789", start + 1);
    std::string numStr = body.substr(start, end - start);
    try {
        return std::stoll(numStr);
    } catch (...) {
        return def;
    }
}

std::string ServidorWeb::escaparJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c; break;
        }
    }
    return out;
}

} // namespace sim_banco
