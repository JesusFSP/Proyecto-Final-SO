#include "AuditorArchivo.h"
#include <sstream>
#include <iostream>
#include <chrono>
#include <iomanip>

AuditorArchivo::AuditorArchivo(const std::string& rutaLog) : rutaLog(rutaLog) {
    archivoLog.open(rutaLog, std::ios::out | std::ios::trunc);
    if (archivoLog.is_open()) {
        archivoLog << "Timestamp_us,Mecanismo,Hilo_ID,Operacion,Cuenta_Origen,Cuenta_Destino,Monto,Estado\n";
    }
}

AuditorArchivo::~AuditorArchivo() {
    if (archivoLog.is_open()) {
        archivoLog.flush();
        archivoLog.close();
    }
}

std::vector<std::shared_ptr<CuentaBancaria>> AuditorArchivo::cargarCuentasCSV(const std::string& rutaCSV) {
    std::vector<std::shared_ptr<CuentaBancaria>> cuentas;
    std::ifstream archivo(rutaCSV);
    if (!archivo.is_open()) {
        std::cerr << "[ERROR] No se pudo abrir el archivo de cuentas: " << rutaCSV << "\n";
        return cuentas;
    }
    std::string linea;
    bool esCabecera = true;
    while (std::getline(archivo, linea)) {
        if (linea.empty()) continue;
        if (esCabecera) { esCabecera = false; continue; }
        std::stringstream ss(linea);
        std::string idStr, titular, saldoStr;
        if (std::getline(ss, idStr, ',') &&
            std::getline(ss, titular, ',') &&
            std::getline(ss, saldoStr, ',')) {
            cuentas.push_back(std::make_shared<CuentaBancaria>(
                std::stoi(idStr), titular, std::stod(saldoStr)));
        }
    }
    return cuentas;
}

void AuditorArchivo::exportarResumenCSV(const std::string& rutaSalida,
                                        const std::vector<std::shared_ptr<CuentaBancaria>>& cuentas,
                                        const std::string& modo) {
    std::ofstream out(rutaSalida, std::ios::out | std::ios::app);
    if (!out.is_open()) return;
    for (const auto& c : cuentas) {
        double saldoFinal = (modo == "ATOMICO") ? c->getSaldoAtomico() : c->getSaldo();
        out << modo << "," << c->getId() << "," << c->getTitular() << ","
            << std::fixed << std::setprecision(2) << saldoFinal << "\n";
    }
}

void AuditorArchivo::registrarEvento(const std::string& modo, int idHilo, const std::string& operacion,
                                     int cuentaOrigen, int cuentaDestino, double monto, bool exito) {
    auto ahora = std::chrono::steady_clock::now().time_since_epoch();
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(ahora).count();

    std::lock_guard<std::mutex> lock(mtxArchivo);
    if (archivoLog.is_open()) {
        archivoLog << us << "," << modo << "," << idHilo << "," << operacion << ","
                   << cuentaOrigen << "," << cuentaDestino << ","
                   << std::fixed << std::setprecision(2) << monto << ","
                   << (exito ? "OK" : "RECHAZADO") << "\n";
    }
}
