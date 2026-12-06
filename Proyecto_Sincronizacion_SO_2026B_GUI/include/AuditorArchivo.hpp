#pragma once

#include <cstdint>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

namespace sim_banco {

struct RegistroAuditoria {
    uint64_t id{0};
    std::string timestamp;
    int hiloId{0};
    std::string mecanismo;
    std::string tipoOperacion;
    int64_t monto{0};
    bool exito{false};
    int64_t saldoResultante{0};
};

class AuditorArchivo {
public:
    explicit AuditorArchivo(const std::string& rutaCsv = "datos/auditoria_transacciones.csv");
    ~AuditorArchivo();

    void reiniciarArchivo();
    void registrarTransaccion(int hiloId,
                              const std::string& mecanismo,
                              const std::string& tipoOperacion,
                              int64_t monto,
                              bool exito,
                              int64_t saldoResultante);

    std::vector<RegistroAuditoria> obtenerUltimosRegistros(size_t maxRegistros = 20) const;
    std::string leerContenidoCompletoCsv() const;
    std::string obtenerRutaCsv() const;

private:
    std::string obtenerTimestampActual() const;

    std::string rutaCsv_;
    mutable std::mutex mtxArchivo_;
    std::ofstream archivo_;
    uint64_t secuencia_{0};
    std::deque<RegistroAuditoria> bufferReciente_;
};

} // namespace sim_banco
