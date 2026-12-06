# Simulador de Concurrencia y Sincronización Bancaria en C++ con Interfaz Gráfica

Proyecto de Sistemas Operativos que implementa un motor concurrente en **C++** acoplado a un **servidor HTTP embebido** y una **interfaz gráfica web en tiempo real** para observar, controlar y auditar distintas primitivas de sincronización sin dependencias externas pesadas.

## Estructura del Proyecto

```text
Proyecto_Sincronizacion_SO_2026B_GUI/
├── include/
│   ├── AuditorArchivo.hpp        # Registro thread-safe en CSV
│   ├── CuentaBancaria.hpp        # Primitivas de sincronización y telemetría
│   ├── GestorTransacciones.hpp   # Orquestación de hilos trabajadores (std::thread)
│   ├── PanelSimulacion.hpp       # Salida informativa en consola
│   └── ServidorWeb.hpp           # Servidor HTTP/JSON ligero en sockets POSIX
├── src/
│   ├── AuditorArchivo.cpp
│   ├── CuentaBancaria.cpp
│   ├── GestorTransacciones.cpp
│   ├── PanelSimulacion.cpp
│   ├── ServidorWeb.cpp
│   └── main.cpp
├── tests/
│   └── test_sincronizacion.cpp   # Pruebas unitarias de consistencia
├── web/
│   ├── index.html                # Panel de control y telemetría visual
│   ├── styles.css                # Estilos oscuros de ingeniería
│   └── app.js                    # Renderizado en vivo de hilos, gráfica y logs
├── datos/                        # Carpeta de salida para auditoría CSV
└── Makefile
```

## Compilación y Ejecución

1. **Compilar el simulador y las pruebas:**
   ```bash
   make
   ```
   *(Opcional: si descomprimiste el archivo y `make` muestra advertencia de reloj por zona horaria, ejecuta `find . -exec touch {} + && make clean && make`).*

2. **Ejecutar las pruebas unitarias:**
   ```bash
   make test
   ```

3. **Iniciar el simulador con Interfaz Gráfica:**
   ```bash
   ./build/sim_banco_so
   ```
   *(Puedes especificar otro puerto como argumento, por ejemplo `./build/sim_banco_so 9090`).*

4. **Abrir el panel en el navegador:**
   Ingresa a **`http://localhost:8080`**.

## Guía Rápida de Demostración

- **Demostrar Condición de Carrera (`Sin Sincronización`):**
  Selecciona *Sin Sincronización (Race Condition)*, fija 12 hilos y baja el retardo a `5 ms` o `0 ms`. Observarás cómo el **Saldo Real** diverge del **Saldo Teórico** debido a actualizaciones perdidas (*lost updates*) y la tarjeta de **Discrepancia** se ilumina en rojo.
- **Demostrar Exclusión Mutua (`std::mutex`):**
  Cambia a *std::mutex* con los mismos parámetros. Los hilos contendrán por el candado (indicador rojo en cada hilo bloqueado), pero la discrepancia permanecerá siempre en `$0`.
- **Demostrar Espera Condicional (`std::condition_variable`):**
  Fija un saldo inicial bajo (ej. `$100`) y monto de operación de `$100`. Los hilos consumidores que encuentren saldo insuficiente pasarán a estado **Suspendido (CondVar)** hasta que un hilo productor realice un depósito.
- **Demostrar Concurrencia Lock-Free (`std::atomic`):**
  Usa operaciones `compare_exchange_weak` (CAS) sin bloquear hilos en el kernel.
- **Demostrar Control de Capacidad (`std::counting_semaphore`):**
  Configura 10 hilos y 2 permisos de semáforo: observarás que como máximo 2 hilos entran simultáneamente a la sección crítica mientras los otros 8 permanecen en estado **Esperando Semáforo**.
