# Simulador Bancario Concurrente

Proyecto de Sistemas Operativos que implementa una simulación bancaria concurrente en C++ con un servidor HTTP embebido y un panel web de telemetría en tiempo real.

La aplicación permite iniciar, pausar, reanudar y detener trabajadores concurrentes, cambiar el mecanismo de sincronización, observar el estado de cada hilo y consultar la auditoría de operaciones desde el navegador.

## Características

- Simulación de operaciones bancarias concurrentes sobre un saldo compartido.
- Comparación de cinco mecanismos:
  - Sin sincronización, para observar condiciones de carrera.
  - `std::mutex`, para exclusión mutua.
  - `std::condition_variable`, para espera condicional cuando no hay fondos.
  - `std::atomic` con CAS, para actualizaciones atómicas.
  - `std::counting_semaphore`, para limitar los cajeros activos.
- Servidor HTTP/JSON implementado con sockets POSIX, sin dependencias externas.
- Panel web con indicadores de saldo real, saldo teórico, discrepancia, throughput, estado de hilos, gráfica y auditoría.
- Registro concurrente de operaciones en formato CSV.
- Pruebas automatizadas para validar los mecanismos de sincronización.

## Estructura

```text
./
├── include/
│   ├── AuditorArchivo.hpp
│   ├── CuentaBancaria.hpp
│   ├── GestorTransacciones.hpp
│   ├── PanelSimulacion.hpp
│   └── ServidorWeb.hpp
├── src/
│   ├── AuditorArchivo.cpp
│   ├── CuentaBancaria.cpp
│   ├── GestorTransacciones.cpp
│   ├── PanelSimulacion.cpp
│   ├── ServidorWeb.cpp
│   └── main.cpp
├── tests/
│   └── test_sincronizacion.cpp
├── web/
│   ├── index.html
│   ├── styles.css
│   └── app.js
├── datos/
│   └── auditoria_transacciones.csv  # Se crea al ejecutar
└── Makefile
```

## Requisitos

- Linux, macOS o WSL.
- `g++` con soporte para las características de concurrencia utilizadas por el proyecto.
- `make`.
- Navegador web moderno.

El servidor usa sockets POSIX, por lo que la ejecución está orientada a sistemas tipo Unix. El `Makefile` concentra las opciones de compilación.

## Compilar

Ejecuta los comandos desde la raíz del repositorio, donde se encuentran el `Makefile` y la carpeta `web`:

```bash
make
```

Esto genera:

- `build/sim_banco_so`: servidor y simulador web.
- `build/test_sincronizacion`: pruebas automatizadas.
- Archivos objeto dentro de `build/`.

Para limpiar los archivos compilados:

```bash
make clean
```

## Ejecutar Las Pruebas

```bash
make test
```

La suite valida la consistencia con mutex, variable de condición, operaciones atómicas, semáforo contador y el registro de auditoría. Una ejecución correcta termina con:

```text
=== Todas las pruebas finalizaron exitosamente ===
```

## Iniciar La Simulación

Inicia el servidor en el puerto predeterminado `8080`:

```bash
./build/sim_banco_so
```

También puedes usar otro puerto:

```bash
./build/sim_banco_so 9090
```

Abre la siguiente dirección en el navegador:

```text
http://localhost:8080
```

Si elegiste otro puerto, reemplaza `8080` por el puerto indicado.

El programa debe ejecutarse desde la raíz del proyecto. Esto permite que el servidor encuentre correctamente `web/index.html`, `web/styles.css` y `web/app.js`.

## Usar El Panel Web

1. Selecciona el mecanismo de sincronización.
2. Define la cantidad de hilos trabajadores.
3. Define los permisos del semáforo cuando uses ese mecanismo.
4. Configura el saldo inicial y el monto de cada operación.
5. Define las operaciones por hilo. Usa `0` para ejecutar continuamente hasta detener la simulación.
6. Ajusta el retardo por operación. Un retardo de `0 ms` genera mayor presión concurrente.
7. Presiona **Iniciar**.
8. Usa **Pausar** y **Reanudar** para controlar los trabajadores.
9. Presiona **Detener** para finalizar la simulación desde el panel.

El panel actualiza aproximadamente cada 120 milisegundos y muestra:

- Saldo real y saldo teórico.
- Discrepancia causada por actualizaciones perdidas.
- Operaciones exitosas y rechazadas.
- Throughput en operaciones por segundo.
- Estado y progreso de cada hilo.
- Evolución del saldo real frente al teórico.
- Últimos eventos de auditoría.

## Escenarios De Demostración

### Condición De Carrera

Selecciona **Sin Sincronización**, usa entre 8 y 12 hilos, un monto elevado y un retardo de `0 ms` o `5 ms`. El saldo real puede separarse del saldo teórico debido a actualizaciones perdidas. La tarjeta de discrepancia aparecerá marcada como error.

### Exclusión Mutua

Selecciona **`std::mutex`** con los mismos parámetros. Los hilos se coordinan mediante exclusión mutua y el saldo debe permanecer consistente, con discrepancia igual a cero.

### Espera Condicional

Selecciona **`std::condition_variable`**, usa un saldo inicial bajo y un monto cercano o superior al saldo disponible. Los hilos que no puedan retirar quedarán suspendidos hasta que exista un depósito o se cumpla la condición de finalización.

### Operaciones Atómicas

Selecciona **`std::atomic`** para observar actualizaciones mediante CAS (`compare_exchange_weak`) sin utilizar un mutex para el saldo atómico.

### Semáforo Contador

Selecciona **`std::counting_semaphore`**, usa más hilos que permisos, por ejemplo 10 hilos y 2 permisos. El panel mostrará hilos esperando un permiso y limitará la cantidad de cajeros activos.

## Auditoría CSV

Al iniciar el programa se crea automáticamente:

```text
datos/auditoria_transacciones.csv
```

El archivo contiene el identificador de operación, hora, hilo, mecanismo, tipo de operación, monto, estado y saldo resultante. El botón **Descargar CSV** del panel permite obtener el contenido actual.

La carpeta `datos/` y los archivos de `build/` son resultados locales de ejecución y no forman parte del código fuente versionado.

## API HTTP Básica

El panel utiliza estas rutas internas del servidor:

| Método | Ruta | Función |
| --- | --- | --- |
| `GET` | `/api/estado` | Obtiene telemetría, hilos, historial y últimos logs. |
| `POST` | `/api/iniciar` | Inicia una simulación con la configuración enviada. |
| `POST` | `/api/pausar` | Pausa los trabajadores. |
| `POST` | `/api/reanudar` | Reanuda los trabajadores. |
| `POST` | `/api/detener` | Detiene la simulación. |
| `POST` | `/api/velocidad` | Cambia el retardo por operación. |
| `GET` | `/api/csv` | Descarga la auditoría CSV. |

## Cerrar El Programa

Presiona **Enter** en la terminal donde se ejecuta el servidor o envía `Ctrl+C`. El programa detendrá los trabajadores, cerrará el servidor web y mostrará un resumen final en consola.

## Consideraciones

- Es una simulación educativa en memoria, no un sistema bancario de producción.
- El modo sin sincronización es intencionalmente inseguro y solo sirve para demostrar condiciones de carrera.
- CAS protege actualizaciones atómicas individuales; no convierte por sí solo una operación entre dos cuentas en una transacción indivisible.
- Los resultados dependen del procesador, sistema operativo, compilador y carga del equipo.
