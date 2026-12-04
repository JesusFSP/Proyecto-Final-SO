#ifndef CUENTA_BANCARIA_H
#define CUENTA_BANCARIA_H

#include <string>
#include <mutex>
#include <atomic>
#include <condition_variable>

/**
 * Clase CuentaBancaria
 * Representa una cuenta financiera compartida por multiples hilos de ejecucion.
 * Implementa atributos protegidos y atomicos para demostrar los distintos
 * mecanismos de sincronizacion estudiados en Sistemas Operativos.
 */
class CuentaBancaria {
private:
    int id;
    std::string titular;
    double saldo;
    std::atomic<double> saldoAtomico;
    mutable std::mutex mtx;
    std::condition_variable cvFondos;

public:
    CuentaBancaria(int id, const std::string& titular, double saldoInicial);
    CuentaBancaria(const CuentaBancaria&) = delete;
    CuentaBancaria& operator=(const CuentaBancaria&) = delete;

    int getId() const;
    std::string getTitular() const;
    double getSaldo() const;
    double getSaldoAtomico() const;
    void reiniciarSaldo(double nuevoSaldo);

    // 1. Sin sincronizacion (expuesto a Condicion de Carrera / Race Condition)
    bool retirarSinSincronizacion(double monto);
    void depositarSinSincronizacion(double monto);

    // 2. Exclusion Mutua mediante Mutex (std::lock_guard)
    bool retirarConMutex(double monto);
    void depositarConMutex(double monto);

    // 3. Operaciones Atomicas Lock-Free (CAS: compare_exchange_weak)
    bool retirarAtomico(double monto);
    void depositarAtomico(double monto);

    // 4. Monitor (Mutex + Variable de Condicion con timeout para evitar inanicion)
    bool retirarConMonitor(double monto, int timeoutMs = 50);

    // Acceso a mutex interno para bloqueo ordenado en transferencias (prevencion de Deadlock)
    std::mutex& getMutex();
};

#endif // CUENTA_BANCARIA_H
