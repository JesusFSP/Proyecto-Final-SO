# Trabajo Final - Sistemas Operativos (2026-B) - UNSA
**Estudiante:** Silva Pino Jesus Francisco  
**Tema:** Sincronización de Procesos e Hilos en Sistemas Bancarios Concurrentes (C++20)

## Estructura del Proyecto
- `CuentaBancaria.h` / `CuentaBancaria.cpp`: Entidad compartida con operaciones sin sincronización, con `std::mutex`, con `std::condition_variable` (Monitor) y con `std::atomic` (CAS lock-free).
- `AuditorArchivo.h` / `AuditorArchivo.cpp`: Persistencia en archivos CSV para carga inicial y bitácora concurrente protegida.
- `GestorTransacciones.h` / `GestorTransacciones.cpp`: Coordinador de hilos concurrentes, semáforo contador (`std::counting_semaphore`) y prevención de interbloqueos.
- `main.cpp`: Banco de pruebas (benchmark) de integridad y rendimiento.
- `cuentas_iniciales.csv`: Dataset inicial de cuentas bancarias.
- `Makefile`: Automatización de compilación en Linux.

## Compilación y Ejecución en Linux (Ubuntu / Debian / Rocky)
```bash
make
./sim_banco_so
```
O compilación manual directa:
```bash
g++ -std=c++20 -O2 -pthread main.cpp CuentaBancaria.cpp AuditorArchivo.cpp GestorTransacciones.cpp -o sim_banco_so
./sim_banco_so
```
