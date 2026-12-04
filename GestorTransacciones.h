#ifndef GESTOR_TRANSACCIONES_H
#define GESTOR_TRANSACCIONES_H

#include <vector>
#include <memory>
#include <string>
#include <semaphore>
#include "CuentaBancaria.h"
#include "AuditorArchivo.h"

struct ResultadoBenchmark {
    std::string mecanismo;
    double tiempoMs;
    double masaMonetariaInicial;
    double masaMonetariaFinal;
    double discrepancia;
    int operacionesExitosas;
    bool integridadPreservada;
};

/**
 * Clase GestorTransacciones
 * Orquesta pools de hilos concurrentes (cajeros/clientes) aplicando
 * los distintos mecanismos de sincronizacion y prevencion de interbloqueos.
 */
class GestorTransacciones {
private:
    std::vector<std::shared_ptr<CuentaBancaria>> cuentas;
    AuditorArchivo& auditor;
    // Semaforo contador (C++20) que limita la concurrencia maxima de acceso a E/S o cajeros activos
    std::counting_semaphore<8> semaforoCajeros{4};

    double calcularMasaTotal(bool usarAtomico = false) const;
    void restaurarSaldosIniciales(const std::vector<double>& saldosBase);

public:
    GestorTransacciones(std::vector<std::shared_ptr<CuentaBancaria>> cuentas, AuditorArchivo& auditor);

    // Transferencia atomica entre dos cuentas previniendo Deadlock con std::scoped_lock
    bool transferirSeguro(int idHilo, int idxOrigen, int idxDestino, double monto);

    ResultadoBenchmark ejecutarSimulacion(const std::string& modo, int numHilos, int opsPorHilo);
};

#endif // GESTOR_TRANSACCIONES_H
