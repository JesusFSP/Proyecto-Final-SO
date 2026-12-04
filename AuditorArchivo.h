#ifndef AUDITOR_ARCHIVO_H
#define AUDITOR_ARCHIVO_H

#include <string>
#include <fstream>
#include <mutex>
#include <vector>
#include <memory>
#include "CuentaBancaria.h"

/**
 * Clase AuditorArchivo
 * Gestiona la persistencia en disco (lectura de cuentas iniciales desde CSV
 * y escritura concurrente segura de logs de auditoria mediante mutex dedicado).
 */
class AuditorArchivo {
private:
    std::string rutaLog;
    std::ofstream archivoLog;
    std::mutex mtxArchivo;

public:
    explicit AuditorArchivo(const std::string& rutaLog);
    ~AuditorArchivo();

    static std::vector<std::shared_ptr<CuentaBancaria>> cargarCuentasCSV(const std::string& rutaCSV);
    static void exportarResumenCSV(const std::string& rutaSalida,
                                   const std::vector<std::shared_ptr<CuentaBancaria>>& cuentas,
                                   const std::string& modo);
    void registrarEvento(const std::string& modo, int idHilo, const std::string& operacion,
                         int cuentaOrigen, int cuentaDestino, double monto, bool exito);
};

#endif // AUDITOR_ARCHIVO_H
