#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <semaphore>
#include <string>
#include <vector>

namespace sim_banco {

enum class MecanismoSincronizacion {
    SIN_SINCRONIZACION = 0,
    MUTEX = 1,
    CONDITION_VARIABLE = 2,
    ATOMIC = 3,
    SEMAPHORE = 4
};

std::string mecanismoToString(MecanismoSincronizacion mec);
MecanismoSincronizacion stringToMecanismo(const std::string& str);

enum class EstadoHilo {
    INACTIVO = 0,
    EJECUTANDO_CRITICA = 1,
    BLOQUEADO_MUTEX = 2,
    ESPERANDO_CV = 3,
    ESPERANDO_SEMAFORO = 4,
    PAUSADO = 5,
    FINALIZADO = 6
};

std::string estadoHiloToString(EstadoHilo estado);

struct InfoHilo {
    int id{0};
    EstadoHilo estado{EstadoHilo::INACTIVO};
    std::string ultimaOperacion{"-"};
    int64_t montoUltimaOp{0};
    uint64_t opsCompletadas{0};
    uint64_t opsRechazadas{0};
};

struct PuntoHistorial {
    uint64_t operacionSeq{0};
    int64_t saldoReal{0};
    int64_t saldoTeorico{0};
};

class CuentaBancaria {
public:
    CuentaBancaria(int64_t saldoInicial,
                   MecanismoSincronizacion mecanismo,
                   int numHilos,
                   int permisosSemaforo = 2);

    void reiniciar(int64_t saldoInicial,
                   MecanismoSincronizacion mecanismo,
                   int numHilos,
                   int permisosSemaforo = 2);

    // Operaciones principales
    bool depositar(int hiloId, int64_t monto, int retardoCriticoUs = 0);
    bool retirar(int hiloId, int64_t monto, int retardoCriticoUs = 0, int timeoutCvMs = 150);

    // Control de estado de simulación
    void detener();
    bool estaDetenida() const;
    void actualizarEstadoHilo(int hiloId, EstadoHilo estado,
                              const std::string& op = "", int64_t monto = 0,
                              bool incCompletada = false, bool incRechazada = false);

    // Getters thread-safe (snapshots fuera de sección crítica)
    int64_t obtenerSaldoReal() const;
    int64_t obtenerSaldoTeorico() const;
    uint64_t obtenerOpsExitosas() const;
    uint64_t obtenerOpsRechazadas() const;
    uint64_t obtenerTotalIntentos() const;
    int obtenerCajerosActivos() const;
    int obtenerPermisosSemaforo() const;
    MecanismoSincronizacion obtenerMecanismo() const;

    std::vector<InfoHilo> obtenerSnapshotHilos() const;
    std::vector<PuntoHistorial> obtenerHistorialSaldo() const;

private:
    void registrarPuntoHistorial(int64_t saldoReal, int64_t saldoTeorico);

    MecanismoSincronizacion mecanismo_;
    int numHilos_;
    int permisosSemaforo_;

    // Estado sin sincronización / protegido por mutex o CV
    int64_t saldo_;
    // Estado para modo std::atomic
    std::atomic<int64_t> saldoAtomico_;
    // Saldo teórico esperado (para detectar condiciones de carrera)
    std::atomic<int64_t> saldoTeorico_;

    // Primitivas de sincronización
    mutable std::mutex mtx_;
    std::condition_variable cvSaldo_;
    std::counting_semaphore<64> semaforo_;
    std::mutex mtxSemaforoSaldo_; // Protege la actualización interna en modo semáforo cuando permisos > 1

    // Telemetría atómica
    std::atomic<uint64_t> opsExitosas_{0};
    std::atomic<uint64_t> opsRechazadas_{0};
    std::atomic<uint64_t> totalIntentos_{0};
    std::atomic<int> cajerosActivos_{0};
    std::atomic<bool> detenida_{false};

    // Telemetría por hilo y curva histórica (protegida por mutex separado de telemetría)
    mutable std::mutex mtxTelemetria_;
    std::vector<InfoHilo> hilos_;
    std::vector<PuntoHistorial> historial_;
};

} // namespace sim_banco
