# cstr-neutralization-esp32

Firmware para un **reactor químico continuo de tanque agitado (CSTR)** que neutraliza ácido cítrico con
bicarbonato de sodio. Usa col morada como indicador de color. Corre en un **ESP32** (C++ / Arduino,
PlatformIO) y sirve un **panel web** propio por Wi-Fi para operar el reactor, ver el pH en tiempo real,
calibrar las bombas y el pH, y descargar los datos de cada corrida.

```
C₆H₈O₇ + 3 NaHCO₃ → Na₃C₆H₅O₇ + 3 H₂O + 3 CO₂
```

> **Estado:** el firmware está adaptado al **montaje real** (relés individuales, pH por el ADC interno,
> DHT11), compila y las 69 pruebas de la lógica pasan. El panel está probado contra un servidor simulado.
> **Todavía no se probó en un ESP32 real** (ver [docs/pendientes-implementacion.md](docs/pendientes-implementacion.md)).

---

## Qué hace

- **Dos bombas de velocidad fija** por relé (A = ácido cítrico + indicador, B = bicarbonato), **agitador**
  por relé y salida de líquido por una **válvula solenoide** (abierta solo en marcha) en serie con una
  **llave de paso manual**, hacia un botellón abierto.
- Mide el **pH** (módulo PH-4502C por el ADC interno del ESP32) y la **temperatura** (DHT11, ±2 °C).
- **Calibración simple de bombas**: se enciende una bomba N segundos, se miden los mL recogidos y queda
  su caudal. Si A y B no dan lo mismo, el panel muestra la relación estequiométrica resultante.
- **Máquina de estados**: En espera → En marcha ⇄ En pausa → Detenido, más Falla y Calibrando. La duración
  de la corrida cuenta **tiempo de bombeo**, así que las pausas no la alteran.
- **Seguridad**: pH sin calibrar o sin lectura válida, y botellón lleno. Un **modo prueba** permite correr sin
  pH para probar bombas, válvula y agitador. Ante una falla se apaga todo de inmediato. No hay
  flotador, detección de 12 V ni interruptor general.
- **Panel web** en modo Access Point, sin internet (es el único control; no hay botones físicos):
  - gráfico de pH en función del tiempo, temperatura, estado de válvula y agitador;
  - receta (duración y concentraciones) con cálculo previo de τ, consumo de reactivos, efluente y
    estequiometría, y bloqueo si no cabe en el botellón o faltan calibrar las bombas;
  - calibración de las bombas y del pH;
  - descarga en CSV de las últimas 10 corridas.
- **Modo simulación** (`env:sim`): un modelo CSTR reemplaza a los sensores para usar el panel completo con
  solo un ESP32 por USB.

## Hardware

| Elemento | Elegido | Notas |
|---|---|---|
| Microcontrolador | ESP32 DevKit V1 (30 pines, ESP32-WROOM) | E/S de 3.3 V |
| Relés | 4 módulos individuales de 5 V (bombas A/B, agitador, válvula) | Activos en bajo (confirmar) |
| Sensor de pH | Kit Hilitand PH0-14 (módulo PH-4502C) + electrodo BNC | Po → divisor 10k/10k → GPIO34 (ADC interno) |
| Temperatura | DHT11 | Mide aire (no es sumergible); módulo a 3.3 V |
| Bombas | 12 V, velocidad fija | Caudal medido a mano desde el panel |
| Salida de líquido | Válvula solenoide ARD-317 por relé + llave de paso manual | Puede no abrir sin presión: probar con agua |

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
| `esp32dev-diagram` | Firmware real con relés en GPIO25/26/27/14, como en el diagrama |
| `sim` | Firmware con sensores simulados (`-DSIMULATION`) |
| `native` | Pruebas Unity de `core/`, `util/`, calibraciones, JSON del panel y modelo simulado |

El entorno real por defecto conserva el pinout original GPIO23/22/21/19. Usa
`pio run -e esp32dev-diagram -t upload` solo si IN1–IN4 están conectados físicamente a GPIO25/26/27/14.
La consola serie muestra el pinout compilado al arrancar.

## Estructura

```
src/
  main.cpp, ReactorApp.*   composición de todo el sistema (inyección de dependencias)
  config/   Pins.h, Constants.h, Features.h, Network.h (Secrets.h opcional, no versionado)
  hal/      DigitalOut (relés), AnalogIn (ADC1)
  devices/  Pump, PumpCalibration, Stirrer, RelayValve, PhSensor, PhCalibration, CalibrationBook,
            Dht11Sensor
  core/     ReactorController, SafetyMonitor, ProcessCalculator, Recipe, Commands, Interfaces.h  ← sin Arduino
  comm/     WebPanel, PanelJson, CommandQueue
  data/     DataLogger, SettingsStore, Sample.h
  sim/      SimulatedReactor, SimFaults.h
  util/     MedianFilter, PeriodicTimer, JsonWriter, Dht11Decoder                              ← sin Arduino
data/       index.html, app.js, chart.umd.min.js.gz   (→ LittleFS)
test/       test_state_machine, test_calculator, test_calibration, test_panel_sim, test_dht11, fakes/
tools/      panel-mock.mjs   (servidor Node que imita al ESP32)
docs/       documentación de instalación, conexionado, componentes y pendientes
```

## Arquitectura en una línea

`HAL → dispositivos → dominio → interfaz`. La lógica de dominio no incluye `Arduino.h` y se prueba en la PC.
`ReactorController` es el **único** objeto que mueve actuadores. El panel web solo empuja comandos a una
cola de FreeRTOS. El ciclo principal es un superloop cooperativo, sin `delay()`.

Las reglas de diseño y las decisiones están en [CLAUDE.md](CLAUDE.md).

## Documentación

| Documento | Contenido |
|---|---|
| [docs/instalacion.md](docs/instalacion.md) | Herramientas, compilación, carga, pruebas, panel simulado, problemas comunes |
| [docs/interfaz-electronica.md](docs/interfaz-electronica.md) | Alimentación, pines, esquemas por bloque, relés, pH, lista de materiales, verificación |
| [docs/especificacion-componentes.md](docs/especificacion-componentes.md) | Qué falta definir de cada componente, cómo averiguarlo y criterios de elección |
| [docs/pendientes-implementacion.md](docs/pendientes-implementacion.md) | Cambios de código y decisiones que faltan, con su ubicación en el código |
| [docs/operacion-y-calibracion.md](docs/operacion-y-calibracion.md) | Uso del panel, calibraciones, procedimiento de una corrida, fallas |
| [docs/problemas-diagrama-electrico.md](docs/problemas-diagrama-electrico.md) | Revisión del diagrama eléctrico: problemas y soluciones |
| [CLAUDE.md](CLAUDE.md) | Especificación completa: montaje, química, hidráulica, arquitectura, API del panel |

## Licencia

[MIT](LICENSE) © 2026 Eduardo Grau
