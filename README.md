# Cuentas Bancarias Concurrentes

Proyecto final del curso **Sistemas Operativos 2026-B** de la Escuela Profesional de Ingeniería de Sistemas, UNSA. La aplicación simula retiros, depósitos y transferencias concurrentes sobre cuentas bancarias y compara distintos mecanismos de sincronización en C++20.

**Estudiante:** Silva Pino Jesús Francisco
**Docente:** Mg. Roni Guillermo Apaza Aceituno
**Tema:** Retiros y transferencias simultáneas

## Objetivo

Evaluar cómo diferentes mecanismos de sincronización afectan la consistencia de los saldos y el tiempo de ejecución cuando varios hilos acceden a cuentas compartidas.

El programa contrasta una implementación intencionalmente insegura con cuatro alternativas sincronizadas:

- **Sin sincronización:** expone la secuencia leer-modificar-escribir a actualizaciones perdidas.
- **Mutex:** protege los retiros y depósitos con `std::mutex` y RAII.
- **Semáforo + mutex:** limita a cuatro los hilos que entran simultáneamente a la región de cajero y conserva la protección del mutex.
- **Monitor:** combina mutex y `std::condition_variable` para esperar hasta que haya fondos, con timeout.
- **CAS atómico:** actualiza el saldo mediante `std::atomic<double>` y `compare_exchange_weak`.

La masa monetaria se calcula como la suma de los saldos antes y después de una prueba de transferencias. Como la carga solo mueve dinero entre cuentas, una ejecución íntegra debe conservar esa suma.

## Arquitectura

| Componente | Responsabilidad |
| --- | --- |
| `CuentaBancaria` | Identidad, titular, saldo y operaciones con/sin mutex, monitor y CAS. |
| `GestorTransacciones` | Crea los hilos, ejecuta la simulación mixta, aplica el semáforo y calcula la masa monetaria. |
| `AuditorArchivo` | Lee las cuentas iniciales y registra eventos concurrentes en CSV mediante un mutex dedicado. |
| `main.cpp` | Ejecuta la prueba de conservación de masa y el benchmark con auditoría. |
| `Makefile` | Automatiza compilación, ejecución y limpieza. |

## Datos y archivos generados

`cuentas_iniciales.csv` contiene las cuentas de entrada con el formato:

```csv
id,titular,saldo_inicial
1001,Carlos Mendoza Quispe,5000
```

El programa crea o actualiza los siguientes archivos, que están excluidos del control de versiones porque son resultados de ejecución:

- `auditoria_transacciones.csv`: eventos muestreados de retiros, depósitos y transferencias, con mecanismo, hilo, monto y estado.
- `resultados_saldos.csv`: saldos finales por cuenta y mecanismo.

## Requisitos

- Linux, macOS o WSL con soporte para C++20.
- `g++` o un compilador compatible con C++20.
- `make`.
- Biblioteca estándar con soporte para `<thread>`, `<semaphore>`, `<atomic>` y `<condition_variable>`.

## Compilación y ejecución

Desde la carpeta del proyecto:

```bash
make
./sim_banco_so
```

También se puede ejecutar directamente mediante el objetivo `run`:

```bash
make run
```

Para eliminar objetos, ejecutable y resultados generados:

```bash
make clean
```

Compilación manual equivalente:

```bash
g++ -std=c++20 -O2 -Wall -Wextra -pthread \
  main.cpp CuentaBancaria.cpp AuditorArchivo.cpp GestorTransacciones.cpp \
  -o sim_banco_so
```

## Escenarios ejecutados

El ejecutable principal realiza dos tipos de prueba:

1. **Conservación de masa:** cinco mecanismos, 16 hilos y 1.500 transferencias por hilo. Muestra tiempo, masa inicial, masa final, discrepancia y estado de integridad.
2. **Simulación mixta:** cinco mecanismos, 8 hilos y 500 operaciones por hilo, mezclando retiros, depósitos y transferencias. Registra eventos y exporta los saldos.

El informe experimental asociado también evalúa configuraciones de 2, 4, 8 y 16 hilos, con tres repeticiones por combinación. En sus resultados, el modo sin sincronización presentó discrepancias monetarias, mientras que mutex, semáforo + mutex, monitor y CAS conservaron la masa al finalizar las operaciones.

## Consideraciones técnicas

- Las transferencias del benchmark se implementan como un retiro seguido de un depósito. En los modos con mutex, cada operación individual está protegida; para una transacción bancaria indivisible entre dos cuentas se requiere mantener ambos bloqueos durante toda la operación.
- CAS hace atómica la actualización de una cuenta, pero el débito y el crédito de una transferencia siguen siendo dos actualizaciones separadas. No proporciona por sí solo atomicidad transaccional entre dos cuentas.
- El código actual representa los saldos como `double` para fines educativos. Un sistema financiero real debería utilizar unidades enteras mínimas, como céntimos, y una base de datos transaccional.
- El modo sin sincronización es deliberadamente inseguro y sirve para visualizar actualizaciones perdidas; no debe utilizarse en un sistema real.
- Los tiempos dependen del procesador, sistema operativo, compilador y carga del equipo. No constituyen una comparación universal.
- El proyecto es una simulación educativa en memoria. No implementa autenticación, autorización, recuperación ante fallos ni durabilidad bancaria.

## Limpieza y reproducción

Cada ejecución reinicia los saldos base antes de continuar con el siguiente mecanismo. Para reproducir una prueba limpia:

```bash
make clean
make run
```

Los archivos generados pueden inspeccionarse con cualquier editor o herramienta compatible con CSV.
