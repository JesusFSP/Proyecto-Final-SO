#include "CuentaBancaria.h"
#include <thread>
#include <chrono>

CuentaBancaria::CuentaBancaria(int id, const std::string& titular, double saldoInicial)
    : id(id), titular(titular), saldo(saldoInicial), saldoAtomico(saldoInicial) {}

int CuentaBancaria::getId() const { return id; }
std::string CuentaBancaria::getTitular() const { return titular; }

double CuentaBancaria::getSaldo() const {
    std::lock_guard<std::mutex> lock(mtx);
    return saldo;
}

double CuentaBancaria::getSaldoAtomico() const {
    return saldoAtomico.load(std::memory_order_acquire);
}

void CuentaBancaria::reiniciarSaldo(double nuevoSaldo) {
    std::lock_guard<std::mutex> lock(mtx);
    saldo = nuevoSaldo;
    saldoAtomico.store(nuevoSaldo, std::memory_order_release);
}

// 1. Implementacion insegura: lectura-modificacion-escritura no atomica
bool CuentaBancaria::retirarSinSincronizacion(double monto) {
    if (saldo >= monto) {
        double temp = saldo;
        // Simula cambio de contexto (preemption) del planificador del SO
        std::this_thread::yield();
        saldo = temp - monto;
        return true;
    }
    return false;
}

void CuentaBancaria::depositarSinSincronizacion(double monto) {
    double temp = saldo;
    std::this_thread::yield();
    saldo = temp + monto;
}

// 2. Implementacion segura con Mutex (RAII mediante std::lock_guard)
bool CuentaBancaria::retirarConMutex(double monto) {
    std::lock_guard<std::mutex> lock(mtx);
    if (saldo >= monto) {
        saldo -= monto;
        return true;
    }
    return false;
}

void CuentaBancaria::depositarConMutex(double monto) {
    std::lock_guard<std::mutex> lock(mtx);
    saldo += monto;
    cvFondos.notify_all(); // Notifica a hilos en espera en el monitor
}

// 3. Implementacion Lock-Free usando bucle CAS (Compare-And-Swap)
bool CuentaBancaria::retirarAtomico(double monto) {
    double actual = saldoAtomico.load(std::memory_order_relaxed);
    while (actual >= monto) {
        if (saldoAtomico.compare_exchange_weak(
                actual, actual - monto,
                std::memory_order_release,
                std::memory_order_relaxed)) {
            return true;
        }
        // Si otro hilo modifico saldoAtomico, 'actual' se actualiza automaticamente
    }
    return false;
}

void CuentaBancaria::depositarAtomico(double monto) {
    double actual = saldoAtomico.load(std::memory_order_relaxed);
    while (!saldoAtomico.compare_exchange_weak(
               actual, actual + monto,
               std::memory_order_release,
               std::memory_order_relaxed)) {
    }
}

// 4. Implementacion tipo Monitor (Exclusion mutua + sincronizacion condicional)
bool CuentaBancaria::retirarConMonitor(double monto, int timeoutMs) {
    std::unique_lock<std::mutex> lock(mtx);
    bool disponible = cvFondos.wait_for(
        lock,
        std::chrono::milliseconds(timeoutMs),
        [this, monto]() { return saldo >= monto; }
    );
    if (disponible && saldo >= monto) {
        saldo -= monto;
        return true;
    }
    return false;
}

std::mutex& CuentaBancaria::getMutex() {
    return mtx;
}
