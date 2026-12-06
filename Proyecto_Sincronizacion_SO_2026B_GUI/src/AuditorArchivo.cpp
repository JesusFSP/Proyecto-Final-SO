#include "AuditorArchivo.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <sstream>

namespace sim_banco {

AuditorArchivo::AuditorArchivo(const std::string& rutaCsv)
    : rutaCsv_(rutaCsv) {
    std::filesystem::path p(rutaCsv_);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path());
    }
    reiniciarArchivo();
}

AuditorArchivo::~AuditorArchivo() {
    std::lock_guard<std::mutex> lock(mtxArchivo_);
    if (archivo_.is_open()) {
        archivo_.flush();
        archivo_.close();
    }
}

void AuditorArchivo::reiniciarArchivo() {
    std::lock_guard<std::mutex> lock(mtxArchivo_);
    if (archivo_.is_open()) {
        archivo_.close();
    }
    archivo_.open(rutaCsv_, std::ios::out | std::ios::trunc);
    if (archivo_.is_open()) {
        archivo_ << "id,timestamp,hilo_id,mecanismo,operacion,monto,estado,saldo_resultante\n";
        archivo_.flush();
    }
    secuencia_ = 0;
    bufferReciente_.clear();
}

std::string AuditorArchivo::obtenerTimestampActual() const {
    using namespace std::chrono;
    auto now = system_clock::now();
    auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
    std::time_t tt = system_clock::to_time_t(now);
    std::tm tmLocal{};
#if defined(_WIN32)
    localtime_s(&tmLocal, &tt);
#else
    localtime_r(&tt, &tmLocal);
#endif
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d.%03lld",
                  tmLocal.tm_hour, tmLocal.tm_min, tmLocal.tm_sec,
                  static_cast<long long>(ms.count()));
    return std::string(buf);
}

void AuditorArchivo::registrarTransaccion(int hiloId,
                                          const std::string& mecanismo,
                                          const std::string& tipoOperacion,
                                          int64_t monto,
                                          bool exito,
                                          int64_t saldoResultante) {
    std::lock_guard<std::mutex> lock(mtxArchivo_);
    uint64_t idActual = ++secuencia_;
    std::string ts = obtenerTimestampActual();
    std::string estadoStr = exito ? "EXITOSA" : "RECHAZADA";

    if (archivo_.is_open()) {
        archivo_ << idActual << ","
                 << ts << ","
                 << hiloId << ","
                 << "\"" << mecanismo << "\","
                 << tipoOperacion << ","
                 << monto << ","
                 << estadoStr << ","
                 << saldoResultante << "\n";
        if (idActual % 10 == 0) {
            archivo_.flush();
        }
    }

    if (bufferReciente_.size() >= 30) {
        bufferReciente_.pop_front();
    }
    bufferReciente_.push_back({
        idActual, ts, hiloId, mecanismo, tipoOperacion, monto, exito, saldoResultante
    });
}

std::vector<RegistroAuditoria> AuditorArchivo::obtenerUltimosRegistros(size_t maxRegistros) const {
    std::lock_guard<std::mutex> lock(mtxArchivo_);
    std::vector<RegistroAuditoria> res;
    size_t count = std::min(maxRegistros, bufferReciente_.size());
    res.reserve(count);
    auto it = bufferReciente_.end();
    for (size_t i = 0; i < count; ++i) {
        --it;
        res.push_back(*it);
    }
    return res;
}

std::string AuditorArchivo::leerContenidoCompletoCsv() const {
    std::lock_guard<std::mutex> lock(mtxArchivo_);
    std::ifstream in(rutaCsv_);
    if (!in.is_open()) {
        return "id,timestamp,hilo_id,mecanismo,operacion,monto,estado,saldo_resultante\n";
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string AuditorArchivo::obtenerRutaCsv() const {
    return rutaCsv_;
}

} // namespace sim_banco
