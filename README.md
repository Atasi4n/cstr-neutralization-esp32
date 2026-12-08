# cstr-neutralization-esp32

Firmware para un **reactor químico continuo de tanque agitado (CSTR)** que neutraliza ácido cítrico con
bicarbonato de sodio. Usa col morada como indicador de color. Corre en un **ESP32** (C++ / Arduino,
PlatformIO) y sirve un **panel web** propio por Wi-Fi para operar el reactor, ver el pH y el CO₂ en tiempo
real, calibrar los sensores y descargar los datos de cada corrida.

```
C₆H₈O₇ + 3 NaHCO₃ → Na₃C₆H₅O₇ + 3 H₂O + 3 CO₂
```

> **Estado:** el firmware compila y las 62 pruebas de la lógica pasan. El panel está probado
> contra un servidor simulado. **Todavía no se probó en un ESP32 real**, y faltan definir algunos componentes
> (ver [docs/pendientes-implementacion.md](docs/pendientes-implementacion.md)).

> **Implementación de módulo de reles pendiente.** Hoy las salidas de las bombas generan PWM a
> 20 kHz con "apagado = nivel bajo". Con un módulo de relés activo en bajo, **las bombas arrancarían al
> encender el ESP32**. Antes hay que implementar el driver de relés; ver
> [docs/interfaz-electronica.md](docs/interfaz-electronica.md#5-módulo-de-relés).

---

## Qué hace

- **Dos bombas** (A = ácido cítrico + indicador, B = bicarbonato) con el mismo caudal, **agitación** y
  **rebose pasivo** hacia un botellón abierto.
- Mide el **pH** y, opcionalmente, el **CO₂ liberado** (sensor NDIR en %; el modelo aún no se eligió).
  El CO₂ está **desactivado** por ahora (`REACTOR_CO2=0`).
- **Máquina de estados**: En espera → En marcha ⇄ En pausa → Detenido, más Falla y Calibrando. La duración
  de la corrida cuenta **tiempo de bombeo**, así que las pausas no alteran la relación tiempo/caudal.
- **Seguridad**: flotador de nivel alto, pérdida de los 12 V de actuadores, sensores sin lectura válida y
  botellón lleno. Ante una falla se apaga todo de inmediato.
- **Controles** físicos (Inicio y Pausa/Stop) y en la web, que pasan por la **misma** cola de comandos.
- **Panel web** en modo Access Point, sin internet:
  - gráfico de pH (y CO₂, si está activado) en función del tiempo;
  - receta con cálculo previo de consumo de reactivos, efluente y CO₂ teórico, y bloqueo si no cabe en el
    botellón;
  - calibración de las bombas y del pH;
  - descarga en CSV de las últimas 10 corridas.
- **Modo simulación** (`env:sim`): un modelo CSTR reemplaza a los sensores para usar el panel completo con
  solo un ESP32 por USB, incluida la inyección de fallas.
- **Temperatura**: DS18B20 en el reactor y, opcionalmente, en las alimentaciones (**ΔT**). La pendiente del
  pH se compensa con la temperatura del reactor.
- **Funciones opcionales** en `src/config/Features.h`: `REACTOR_TEMPERATURE` (activada) y `REACTOR_CO2`
  (desactivada). Con una función apagada, el panel oculta todo lo relacionado.

## Hardware

| Elemento | Elegido | Notas |
|---|---|---|
| Microcontrolador | ESP32 Wromkit (ESP32-WROOM, DevKit) | E/S de 3.3 V |
| Actuadores | Módulo de relés Bestep 5 V | Todo/nada; falta confirmar el nivel de disparo y el número de canales |
| Sensor de pH | Electrodo BNC + módulo analógico 0–5 V | Necesita el ADS1115 y un divisor resistivo |
| ADC | ADS1115 (I2C) |  |
| Sensor de CO₂ | NDIR en % (MH-Z16, SprintIR-W…) | **Pendiente**; medición desactivada (`REACTOR_CO2=0`) |
| Bombas | 12 V, peristálticas o de diafragma | El modelo no afecta al código; se calibran desde el panel |
| Flotador | Normalmente cerrado | Cable roto = falla |

Conexionado completo: [docs/interfaz-electronica.md](docs/interfaz-electronica.md).

## Inicio rápido

Requisitos: VS Code con PlatformIO y un ESP32 por USB. La guía completa está en
[docs/instalacion.md](docs/instalacion.md).

```bash
pio run -e sim -t uploadfs     # sube el panel (data/) a LittleFS
pio run -e sim -t upload       # firmware en modo simulación
pio device monitor             # log por serie a 115200
```

Después, conéctate a la red Wi-Fi **`Reactor-CSTR`** (clave `reactor-cstr`) y abre **http://192.168.4.1**.

Para probar sin placa:

- Panel web: ejecuta `node tools/panel-mock.mjs` y abre http://localhost:8080.
- Lógica en la PC: ejecuta `pio test -e native`.

## Entornos de PlatformIO

| Entorno | Uso |
|---|---|
| `esp32dev` | Firmware real (por defecto) |
| `sim` | Firmware con sensores simulados (`-DSIMULATION`) |
| `native` | Pruebas Unity de `core/`, `util/`, calibraciones, JSON del panel y modelo simulado |

## Estructura

```
src/
  main.cpp, ReactorApp.*   composición de todo el sistema (inyección de dependencias)
  config/   Pins.h, Constants.h, Features.h, Network.h (Secrets.h opcional, no versionado)
  hal/      PwmOutput, DigitalIn, Ads1115Adc
  devices/  Pump, PumpCalibration, PhSensor, PhCalibration, CalibrationBook, TemperatureArray,
            LevelSwitch, RailMonitor, Button, Stirrer
  core/     ReactorController, SafetyMonitor, ProcessCalculator, Recipe, Commands,
            Co2Estimator (+ SweepEstimator, DirectFlowEstimator), Interfaces.h   ← sin Arduino
  comm/     WebPanel, PanelJson, CommandQueue, PhysicalControls
  data/     DataLogger, SettingsStore, Sample.h
  sim/      SimulatedReactor, SimFaults.h
  util/     MedianFilter, PeriodicTimer, Debouncer, JsonWriter                   ← sin Arduino
data/       index.html, app.js, chart.umd.min.js.gz   (→ LittleFS)
test/       test_state_machine, test_calculator, test_calibration, test_panel_sim, fakes/
tools/      panel-mock.mjs   (servidor Node que imita al ESP32)
docs/       documentación de instalación, conexionado, componentes y pendientes
```

## Arquitectura en una línea

`HAL → dispositivos → dominio → interfaz`. La lógica de dominio no incluye `Arduino.h` y se prueba en la PC.
`ReactorController` es el **único** objeto que mueve actuadores. La web y los botones solo empujan comandos a
una cola de FreeRTOS. El ciclo principal es un superloop cooperativo, sin `delay()`.

Las reglas de diseño y las decisiones están en [CLAUDE.md](CLAUDE.md).

## Documentación

| Documento | Contenido |
|---|---|
| [docs/instalacion.md](docs/instalacion.md) | Herramientas, compilación, carga, pruebas, panel simulado, problemas comunes |
| [docs/interfaz-electronica.md](docs/interfaz-electronica.md) | Alimentación, pines, esquemas por bloque, relés, pH, lista de materiales, verificación |
| [docs/especificacion-componentes.md](docs/especificacion-componentes.md) | Qué falta definir de cada componente, cómo averiguarlo y criterios de elección |
| [docs/pendientes-implementacion.md](docs/pendientes-implementacion.md) | Cambios de código y decisiones que faltan, con su ubicación en el código |
| [docs/operacion-y-calibracion.md](docs/operacion-y-calibracion.md) | Uso del panel, calibraciones, procedimiento de una corrida, fallas |
| [CLAUDE.md](CLAUDE.md) | Especificación completa: química, hidráulica, arquitectura, API del panel |

## Licencia

[MIT](LICENSE) © 2026 Eduardo Grau
