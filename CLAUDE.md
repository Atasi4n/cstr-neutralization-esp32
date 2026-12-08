# cstr-neutralization-esp32

Firmware para un **reactor químico continuo (CSTR) de neutralización** ácido cítrico + bicarbonato de sodio,
con col morada como indicador de color. Corre en un **ESP32**, en **C++ con el framework de Arduino**,
compilado con **PlatformIO en VS Code**. Diseño **orientado a objetos**.

> Idioma del proyecto: español (comentarios, docs, UI del panel). Identificadores de código en inglés.

---

## 1. Descripción del sistema

- Contenedor con **2.5 L de agua destilada** al inicio (volumen útil). Recipiente total recomendado 4–5 L
  (espacio de cabeza para espuma).
- **Dos bombas separadas, mismo caudal**: bomba A = solución de ácido cítrico (+ indicador),
  bomba B = solución de bicarbonato de sodio.
- **Agitación** dentro del reactor (originalmente hélice; ver decisiones pendientes: se recomienda agitador
  magnético por el sellado de la tapa).
- **Salida continua de líquido** con caudal igual a la suma de las entradas → se resuelve con **rebose
  interno pasivo** (no con una tercera bomba). La salida cae a un **botellón abierto** (≥ 19 L).
- **Sensores dentro del reactor**: pH y temperatura.
- **Requisito nuevo**: medir el **CO₂ liberado** → el reactor pasa a ser **cerrado** con una **salida de gas**.
- **Panel de control** (web servida por el ESP32): gráfico de **pH vs tiempo**, **temperatura actual**,
  y ahora también CO₂.
- **Controles**: botón **Inicio** y botón **Pausa/Stop** (1ª pulsación pausa, 2ª pulsación en pausa = stop),
  **físicos y digitales**. **Interruptor general de alimentación** (físico).
- La corrida se configura por una **relación tiempo/caudal calculada previamente** (receta).

### Hardware específico: PENDIENTE
Los modelos exactos de **sensores y bombas se definirán más tarde**. El código debe programarse contra
**interfaces** (`Sensor`, `GasSensor`, `Co2Estimator`, `Pump` con `PumpCalibration`) para que cambiar de modelo
sea agregar una clase nueva y cambiar una línea en `ReactorApp`. No asumir un modelo concreto en la lógica.

**Componentes ya elegidos** (2026-12-05):
- Placa: **ESP32 Wromkit** (ESP32-WROOM genérica, entradas de 3.3 V).
- Actuadores: **módulo relé Bestep 5 V** → las bombas y demás actuadores quedan **todo/nada** (sin PWM;
  el caudal lo fija la bomba). Falta el driver `Relay*` y confirmar nivel de disparo y nº de canales.
- pH: **sensor de pH con electrodo BNC, salida analógica 0–5 V aprox., alimentación 5 V** (MTLAB SB26;
  chip y pinout no publicados). La salida supera 3.3 V: requiere ADS1115 o divisor.
- **Temperatura: activada** (`REACTOR_TEMPERATURE=1`, DS18B20; modelo de sonda por definir).
- **CO₂: desactivado** (`REACTOR_CO2=0`): sin sensor, estimador ni bomba de aire de barrido.

Candidatos discutidos (solo referencia, nada decidido):
- pH: sonda de vidrio + módulo analógico **aislado** + ADC externo **ADS1115** (I2C).
- Temperatura: **DS18B20** sumergible (OneWire), opcionalmente 3 sondas (reactor, alimentación A y B).
- CO₂: sensor NDIR **de rango en %** (no ppm). Ej.: Winsen **MH-Z16** (versiones 0–5/10/15 %Vol, UART) o
  GSS **SprintIR-W** (0–5/20/60/100 %, UART, flujo pasante). **MH-Z19 y SCD30 NO sirven** (400–10 000 ppm:
  se saturan con el gas del reactor, que es ~100 % CO₂). Ojo: plazos de entrega largos en algunos.
- Bombas: **peristálticas** si el caudal es bajo (caudal ∝ RPM, casi insensible a contrapresión);
  **diafragma** si se mantiene 1–2 L/min por bomba (menos precisas, requieren calibración individual).

---

## 2. Química y números del proceso

**Reacción:** C₆H₈O₇ + 3 NaHCO₃ → Na₃C₆H₅O₇ + 3 H₂O + 3 CO₂

Con caudales iguales, la neutralización exacta exige **[NaHCO₃] = 3 × [ácido cítrico]** en las alimentaciones.

Concentraciones propuestas (a confirmar):

| Alimentación | Concentración | Masa por litro |
|---|---|---|
| Ácido cítrico | 0.05 M | 9.6 g/L anhidro (192.12 g/mol) / 10.5 g/L monohidrato (210.14 g/mol) |
| NaHCO₃ | 0.15 M | 12.6 g/L (84.01 g/mol) |

Dentro del reactor todo queda a la mitad: citrato 0.025 M, CO₂ generado **0.075 mol por litro de efluente**.
CO₂ por litro de efluente (reactivo limitante): `min(3·C_cit, C_bic) / 2`.

**pH esperado (estimaciones):**
- Inicio (agua destilada): ~5.5–6, lectura inestable (baja conductividad) → normal.
- Exceso de ácido: ~2.4 → col morada **roja**.
- Equivalencia: **~6.3** (no 7; tampón CO₂ disuelto/citrato) → **violeta**. Si el CO₂ escapa, sube a ~7.5–8.
- Exceso de bicarbonato: ~7.5–8.3 → **azul / verde azulado**.

**Temperatura:** con reactivos ya disueltos el efecto térmico es **mínimo (~−0.1 a −0.3 °C)**
(HCO₃⁻+H⁺→CO₂(g) ≈ +13 kJ/mol; CO₂ que queda disuelto ≈ −7 kJ/mol). Del orden del ruido y de la exactitud
del DS18B20 (±0.5 °C). Por eso se propone mostrar **ΔT = T_reactor − T_alimentación** además de T actual.

**Indicador:** debe ir **en la alimentación** (preferible en la de ácido cítrico; las antocianinas se degradan en
medio alcalino). Si solo está en el agua inicial, se lava: queda e^(−t/τ) (5 % tras 3τ).

---

## 3. Hidráulica

- Tiempo de residencia: **τ = V / Q_total = 2.5 L / (2·Q_bomba)**.
- Concentración en el reactor tras el arranque ∝ (1 − e^(−t/τ)); ~95 % en 3τ, ~99 % en 5τ.
- **Llegar a estado estable consume siempre 3–5 volúmenes de reactor (7.5–12.5 L de efluente) sin importar el
  caudal**; el caudal solo cambia el tiempo.

| Q por bomba | Q total | τ | 3τ | CO₂ máx. generado (0.05/0.15 M, ~28 °C) |
|---|---|---|---|---|
| 0.1 L/min | 0.2 L/min | 12.5 min | 37 min | 0.37 L/min |
| 0.25 L/min | 0.5 L/min | 5 min | 15 min | 0.9 L/min |
| 1 L/min | 2 L/min | 1.25 min | 3.8 min | 3.7 L/min |
| 2 L/min | 4 L/min | 0.6 min | 1.9 min | 7.4 L/min |

- Rango original: **1–2 L/min (pendiente de confirmar si es por bomba o total)**. Recomendación: 0.2–0.5 L/min
  por bomba. El firmware debe aceptar cualquier caudal configurado.
- Nivel: **rebose interno** + **flotador de nivel alto** como seguridad (dispara FAULT).
- El panel debe calcular **consumo por reactivo y efluente total** antes de iniciar y **bloquear el inicio** si
  supera la capacidad del botellón configurada.

---

## 4. Medición de CO₂ (requisito nuevo)

- Se mide el **CO₂ liberado a la fase gas**, no el total producido: parte sale disuelta (~0.03 mol/L a
  25–30 °C bajo 1 atm de CO₂) por la salida líquida y sigue burbujeando en el botellón. Documentarlo así.
- Magnitud a reportar: **pendiente** (ppm/%, mL/min, acumulado). Propuesta del panel: **flujo (mL/min),
  acumulado (mL) y eficiencia de liberación vs teórico estequiométrico**.
- Dos arquitecturas (decisión pendiente) → implementadas como **Strategy** (`Co2Estimator`):
  - **A. Barrido con aire** (`SweepEstimator`): bomba de aire con flujo conocido por el espacio de cabeza +
    sensor en %. `Q_CO2 = Q_aire · x / (1 − x)`. Contra: arrastra CO₂ disuelto y **sube el pH**.
  - **B. Flujo directo** (`DirectFlowEstimator`): sensor de flujo de gas (+ opcional NDIR 0–100 % para pureza).
    No altera el pH; transitorio inicial mientras se purga el aire del espacio de cabeza.
- Retraso: la señal de CO₂ va atrasada respecto al pH (lavado del espacio de cabeza + respuesta del sensor).

### Impactos físicos (para tener en cuenta, no son del firmware)
Tapa sellada con prensaestopas; agitador magnético (el eje de una hélice fuga gas); trampa en U en la salida
líquida (profundidad > contrapresión de la línea de gas, ~10–15 cm); **nunca una válvula que cierre la línea de
gas** + alivio de presión; trampa de espuma/condensado y secante antes del sensor; sonda de pH inclinada 15–45°
lejos de las burbujas; ventilar el aula.

---

## 5. Arquitectura del firmware

Capas; cada una solo conoce a la de abajo. **La lógica de dominio no incluye `Arduino.h`** (se prueba en la PC).

| Capa | Responsabilidad | Clases |
|---|---|---|
| HAL | Envolver periféricos del ESP32 | `PwmOutput`, `DigitalIn`, `Ads1115Adc`, `UartPort` |
| Dispositivos | Sensores/actuadores en unidades físicas | `Pump`, `PumpCalibration`, `Stirrer`, `AirPump`, `PhSensor`, `PhCalibration`, `TemperatureArray`, `GasSensor` (+ implementaciones), `LevelSwitch`, `Button` |
| Dominio | Reglas del proceso | `ReactorController`, `SafetyMonitor`, `ProcessCalculator`, `Recipe`, `Co2Estimator` (+ `SweepEstimator`, `DirectFlowEstimator`), `Commands.h` |
| Interfaz | Entradas/salidas de usuario | `WebPanel`, `PhysicalControls`, `CommandQueue` |
| Infraestructura | Datos y persistencia | `Sample`, `DataLogger`, `SettingsStore`, `MedianFilter<N>`, `PeriodicTimer` |

`ReactorApp` compone todo en `begin()` con **inyección de dependencias por constructor**. `main.cpp`:

```cpp
#include <Arduino.h>
#include "ReactorApp.h"
ReactorApp app;
void setup() { app.begin(); }
void loop()  { app.update(); }
```

### Interfaces base
```cpp
class Sensor {
public:
  virtual bool begin() = 0;
  virtual void update(uint32_t nowMs) = 0;   // NUNCA bloquea
  virtual bool healthy() const = 0;          // lectura reciente y en rango
  virtual ~Sensor() = default;
};
class GasSensor : public Sensor {
public:
  virtual float concentrationPct() const = 0;
};
class Co2Estimator {
public:
  virtual void update(uint32_t nowMs) = 0;
  virtual float rateMlMin() const = 0;
  virtual float cumulativeMl() const = 0;
  virtual ~Co2Estimator() = default;
};
```

### Responsabilidades clave
- **`Pump`**: `setFlow(lpm)`, `stop()`, `dispensedLiters()` (integra caudal). Usa `PumpCalibration`
  (recta `flow = a·duty + b`, duty mínimo de arranque; `dutyFor(lpm)`; ajuste desde puntos medidos en el panel;
  persistida en NVS). Calibración: correr la bomba a un duty 60 s, el usuario ingresa los mL recogidos.
- **`PhSensor`**: voltaje del ADS1115 → filtro de mediana (picos por burbujas) → `PhCalibration` de 2–3 puntos
  (buffers 4/7/10) → compensación de pendiente de Nernst con la temperatura (referencia a `TemperatureArray`).
- **`TemperatureArray`**: un bus OneWire, hasta 3 sondas por dirección (reactor, alimentación A, B).
  Lectura **asíncrona** (`setWaitForConversion(false)`, leer ~750 ms después de pedir).
- **`LevelSwitch`**: antirrebote; cableado **normalmente cerrado** (cable roto = falla).
- **`ProcessCalculator`**: τ, efluente total, consumo por reactivo, CO₂ teórico (reactivo limitante),
  validación de receta contra capacidad del botellón.
- **`SafetyMonitor`**: devuelve `FaultFlags` (bitmask): nivel alto; pH o CO₂ sin lectura válida > N s;
  caída del riel de 12 V (divisor a GPIO36; el ESP32 puede seguir vivo por USB); efluente ≥ 90 % de capacidad.
- **`ReactorController`**: única fuente de verdad y **único objeto que mueve actuadores**.
- **`CommandQueue`**: envuelve un `xQueue` de FreeRTOS. **Obligatoria**: los callbacks de AsyncWebServer corren
  en otra tarea; nunca llamar al controlador directamente desde ellos.
- **`PhysicalControls`**: lee los `Button` y empuja `Start` / `PauseStop` a la **misma** cola que la web.
- **`WebPanel`**: modo **Access Point**, `AsyncWebServer` + `AsyncWebSocket`. Sirve `index.html`, `app.js`,
  `chart.umd.min.js` desde **LittleFS** (sin CDN: no hay internet en AP). Emite JSON 1 Hz; al conectar un cliente
  envía estado + historial reciente. REST: ver §12 "API del panel".
- **`Sample`**: struct compacto: t, pH, T reactor, T alim. A, T alim. B, CO₂ %, CO₂ mL/min, CO₂ acumulado,
  caudales A/B, estado, fallas.
- **`DataLogger`**: buffer circular en RAM (~600 muestras = 10 min) + CSV por corrida en LittleFS
  (flush cada ~10 s). No guardar horas completas en RAM (no cabe con Wi-Fi activo).
- **`SettingsStore`**: `Preferences` (NVS), namespaces `pump`, `ph`, `co2`, `recipe`.

### Receta (`Recipe`)
Caudal por bomba (L/min), duración de bombeo (s), concentraciones de alimentación (M), capacidad del botellón (L),
flujo de aire de barrido (L/min, si aplica).

---

## 6. Máquina de estados (`ReactorController`)

`enum class State { Idle, Running, Paused, Stopped, Fault }` + `switch` con `onEnter()`/`onExit()`.

| Estado | Evento | Siguiente | Acción |
|---|---|---|---|
| Idle | `Start` (receta válida) | Running | Bombas al duty calibrado; agitador y aire ON |
| Running | `PauseStop` | Paused | Bombas OFF; agitador y registro siguen; cronómetro congelado |
| Paused | `Start` | Running | Reanuda |
| Paused | `PauseStop` | Stopped | Fin de corrida |
| Running | tiempo de bombeo ≥ duración | Stopped | Fin normal |
| cualquiera | falla | Fault | Todo OFF inmediatamente |
| Stopped / Fault | `Reset` (falla resuelta) | Idle | Operador confirmó vaciado y rellenado |

- La duración cuenta **tiempo de bombeo**, no tiempo de reloj (las pausas no alteran la relación tiempo/caudal).
- En `Stopped` seguir registrando ~2 min para capturar la cola de CO₂.
- Orden en cada `update()`: **1) seguridad → 2) comandos de la cola → 3) lógica del estado**.

```cpp
void ReactorController::update(uint32_t now) {
  FaultFlags f = safety_.evaluate();
  if (f.any() && state_ != State::Fault) transitionTo(State::Fault);
  Command cmd;
  while (queue_.pop(cmd)) handle(cmd);
  if (state_ == State::Running) {
    pumpedMs_ += now - lastMs_;
    if (pumpedMs_ >= recipe_.durationMs()) transitionTo(State::Stopped);
  }
  lastMs_ = now;
}
```

---

## 7. Ejecución

**Superloop cooperativo** con `PeriodicTimer` basado en `millis()`:

| Cada | Qué |
|---|---|
| 10 ms | `PhysicalControls.update()`, `controller.update()` |
| 100 ms | `update()` de cada sensor (cada uno maneja su propio ritmo) |
| 1 s | Armar `Sample`, `DataLogger.append()`, `WebPanel.broadcast()` |

Única concurrencia real: la tarea de AsyncTCP → aislada con `CommandQueue` + snapshot de `Sample` protegido con mutex.

---

## 8. Reglas de código (obligatorias)

- **Nada de `delay()`** ni lecturas bloqueantes en el loop.
- **Nada de `String`** ni `new`/`malloc` en el loop. Objetos estáticos creados una vez en `ReactorApp`.
- **Solo `ReactorController` toca actuadores.** Botones y web solo empujan `Command`s.
- Dominio (`src/core/`, `src/util/`) **sin dependencias de Arduino** → compila en `env:native`.
- **No usar el ADC interno para pH** (ruidoso, no lineal; **ADC2 no funciona con Wi-Fi activo**). Usar ADS1115.
- **ESP32 Arduino core 3.x**: API LEDC nueva (`ledcAttach(pin, freq, res)`, `ledcWrite(pin, duty)`), encapsulada
  solo en `PwmOutput`.
- Pines de bombas con **pull-down** en el gate del MOSFET; evitar pines strapping (0, 2, 5, 12, 15) para salidas,
  para que nada arranque al encender. Diodo flyback en cada motor.
- Al arrancar el firmware: **todos los actuadores apagados** y estado `Idle`.
- El interruptor general corta físicamente los 12 V de actuadores (con fusible); el firmware lo detecta, no lo sustituye.
- Antirrebote de botones ~50 ms.
- Usar `SIMULATION` (`env:sim`) para desarrollar sin hardware: `SimulatedReactor` implementa las interfaces de sensor
  con el modelo CSTR (pH y CO₂ en función de τ y receta).

---

## 9. Mapa de pines (TENTATIVO, ajustar al elegir hardware)

| Función | GPIO |
|---|---|
| Bomba A (PWM) | 25 |
| Bomba B (PWM) | 26 |
| Agitador (PWM) | 27 |
| Bomba de aire (PWM, si aplica) | 32 |
| Botón Inicio (pull-up interno) | 18 |
| Botón Pausa/Stop (pull-up interno) | 19 |
| Flotador nivel alto | 23 |
| OneWire (DS18B20) | 4 |
| I2C SDA / SCL (ADS1115) | 21 / 22 |
| UART2 RX / TX (sensor CO₂) | 16 / 17 |
| Sensado riel 12 V (divisor, ADC1) | 36 |

Definidos como `constexpr` en `src/config/Pins.h`.

---

## 10. Estructura y herramientas

```
cstr-neutralization-esp32/
├── CLAUDE.md
├── README.md
├── docs/         instalacion, interfaz-electronica, especificacion-componentes,
│                 pendientes-implementacion, operacion-y-calibracion
├── platformio.ini
├── src/
│   ├── main.cpp
│   ├── ReactorApp.h/.cpp
│   ├── config/   Pins.h, Constants.h
│   ├── hal/      PwmOutput, DigitalIn, Ads1115Adc, UartPort
│   ├── devices/  Pump, PumpCalibration, Stirrer, AirPump, PhSensor, PhCalibration,
│   │             TemperatureArray, GasSensor, <implementaciones>, LevelSwitch, Button
│   ├── core/     ReactorController, SafetyMonitor, ProcessCalculator, Recipe,
│   │             Co2Estimator, SweepEstimator, DirectFlowEstimator, Commands.h
│   ├── comm/     WebPanel, PhysicalControls, CommandQueue
│   ├── data/     DataLogger, SettingsStore, Sample.h
│   ├── sim/      SimulatedReactor (solo con -DSIMULATION)
│   └── util/     MedianFilter.h, PeriodicTimer.h
├── data/         index.html, app.js, chart.umd.min.js.gz   (→ LittleFS)
└── test/         test_state_machine/, test_calculator/, test_calibration/
```

Entornos PlatformIO:
- `esp32dev`: firmware real. Plataforma **pioarduino** (Arduino core 3.x), `board_build.filesystem = littlefs`, C++17.
- `sim`: igual + `-DSIMULATION`.
- `native`: pruebas Unity en la PC de `core/` y `util/` (en Windows requiere gcc de MSYS2/MinGW-w64 en el PATH).

Librerías: ArduinoJson 7, OneWire, DallasTemperature, Adafruit ADS1X15, ESP32Async/AsyncTCP,
ESP32Async/ESPAsyncWebServer (fork mantenido). Fijar versiones en `platformio.ini`.

Comandos: `pio run`, `pio run -t upload`, `pio device monitor`, `pio run -t uploadfs` (sube `data/`),
`pio test -e native`.

---

## 11. Decisiones pendientes

1. **Modelos de sensores y bombas** (se especificarán más tarde).
2. **Caudal**: ¿1–2 L/min por bomba o total? ¿Se puede bajar a 0.2–0.5 L/min?
3. **Magnitud de CO₂** a reportar y **arquitectura A (barrido) o B (flujo directo)**.
4. **Agitación**: ¿hélice obligatoria o se acepta agitador magnético?
5. Mostrar **ΔT** respecto a la alimentación (requiere sondas extra).
6. Concentraciones definitivas de las alimentaciones.
7. Panel: solo web en AP o también pantalla física local.

---

## 12. Estado de la implementación

`esp32dev` y `sim` compilan; 62 pruebas pasan en `env:native`; el panel está probado contra
`tools/panel-mock.mjs` (`node tools/panel-mock.mjs` → http://localhost:8080). **Nada probado aún en un ESP32 real.**

### Decisiones de implementación (desvíos o precisiones respecto a lo anterior)

- **Fallas en `Idle`** no pasan a `Fault`: solo bloquean el inicio (encender con el interruptor general
  apagado o con el NDIR calentando no exige Reset). Desde `Running`/`Paused`/`Stopped` sí van a `Fault`.
- **`Reset` ignora `EffluentFull`**: Reset = el operador vació el botellón; los totales se ponen a cero al volver a `Idle`.
- **Estado extra `Calibrating`** (calibración de bombas): solo desde `Idle`; corre una bomba a duty fijo N s y vuelve
  a `Idle`; `PauseStop` aborta. Solo `HighLevel`/`RailLost` lo llevan a `Fault` (el pH puede no estar calibrado aún).
- **Comandos de configuración** (`PumpCal*`, `PhCal*`, `TempAssign`) viajan por la MISMA cola; `ReactorController`
  los acepta solo en `Idle` y los reenvía a `ConfigHandler` (implementado por `ReactorApp`: NVS + calibraciones).
- **Validación de receta** también contra el caudal máximo calibrado de las bombas (`FlowLimits`).
- **Interfaces** en `src/core/Interfaces.h` (no en `devices/`) para que el dominio no dependa de dispositivos;
  extras: `PhProbe`, `TemperatureProbes`, `GasFlowSensor`, `BinaryInput`, `FlowActuator`, `PowerActuator`.
  `CalibratedPhProbe` (devices) agrega voltaje crudo + calibración.
- **Particiones `huge_app.csv`**: 3 MB de app, ~900 KB de LittleFS, **sin OTA**.
- **Corridas**: un CSV por corrida en `/runs/run_NNNN.csv` (número persistente en NVS, namespace `run`);
  se conservan 10 y se borran las más viejas al iniciar otra o si falta espacio.
- **Chart.js** se sirve como `data/chart.umd.min.js.gz` (AsyncWebServer agrega `Content-Encoding: gzip`).
- **JSON del panel** con `JsonWriter` (snprintf sobre buffer fijo, sin heap). ArduinoJson solo para parsear
  los POST en los callbacks web.
- **Simulación**: la sonda de pH simulada entrega voltaje y pasa por `PhCalibration` como la real;
  se puede "sumergir" en un buffer y provocar fallas (`/api/sim/*`).
- **NVS**: namespaces `pump`, `ph`, `recipe`, `temp` (direcciones de sondas por rol), `run`.
- **Temperatura opcional** (`src/config/Features.h`, `REACTOR_TEMPERATURE`, por defecto **1**): con 0 no se
  compila `TemperatureArray`, `temps_` es `NoTemperatureProbes` (NAN), el pH se compensa a 25 °C fijos, el
  CSV deja vacías las columnas de T y el panel oculta lo marcado `.tempOnly` (status `temp: false`).
  Desactivar: `build_flags = -DREACTOR_TEMPERATURE=0`.
- **CO₂ opcional** (`REACTOR_CO2`, por defecto **0**): con 0, `co2Sensor_` y `co2Estimator_` son `nullptr` (sin
  falla `Co2Stale`), el controlador recibe `airPump = nullptr` (`maxAirLpm = 0`: una receta con aire de barrido
  > 0 se rechaza; la bomba de aire no aparece en la calibración) y el panel oculta lo marcado `.co2Only`
  (status `co2: false`). La vista previa de la receta sigue mostrando el CO₂ teórico. En `sim`, con 1 se usa
  el sensor simulado y `SweepEstimator`; en `esp32dev`, con 1 compila con un `#warning` hasta tener el driver.

### API del panel

WebSocket `/ws`: `status` (1 Hz), `cal` (cada 2 s y al cambiar), `history` (al conectar).
REST: `GET/POST /api/recipe`, `POST /api/recipe/preview`, `POST /api/cmd/{start,pause,reset}`,
`GET /api/run.csv` (corrida actual), `GET /api/runs`, `GET /runs/<archivo>`,
`POST /api/cal/pump/{run,point,save,clear}`, `POST /api/cal/ph/{capture,save,clear}`, `POST /api/cal/temp`,
solo simulación: `POST /api/sim/fault`, `POST /api/sim/buffer`.

### Se puede hacer ahora (sin hardware definitivo)

- [x] Calibración de bombas desde el panel (estado `Calibrating`, puntos duty/mL, ajuste, NVS).
- [x] Calibración de pH desde el panel (buffers 4/7/10, ajuste a temperatura media, NVS).
- [x] Rechazar recetas cuyo caudal supere el máximo calibrado de la bomba.
- [x] Guardar varias corridas (`/runs/run_NNNN.csv`), listado y descarga en el panel, borrado de las viejas.
- [x] Inyección de fallas en `sim` desde el panel (nivel alto, sin 12 V, pH muerto) + sonda en buffer.
- [x] Asignar sondas DS18B20 a roles por dirección, guardado en NVS.
- [x] Más pruebas: calibración, `Co2Stale`, cola tras `Fault`, límites de caudal, JSON, simulación
      (el antirrebote de `LevelSwitch` queda cubierto por las pruebas de `Debouncer`; la clase usa Arduino).
- [x] Servir Chart.js comprimido (`.gz`, 70 KB).
- [x] `.gitattributes` (LF).
- [x] Documentar las decisiones de implementación (arriba).
- [ ] Probar `env:sim` en cualquier ESP32 de desarrollo (solo USB): Wi-Fi, panel, cola de comandos, CSV,
      calibraciones y NVS. **Requiere una placa conectada.**

### Bloqueado (requiere decisiones o hardware)

- [ ] Driver del sensor de CO₂ (`GasSensor` + `UartPort`) — falta elegir modelo (decisión 1/3).
- [ ] Arquitectura de CO₂: barrido (`SweepEstimator`) o flujo directo (`DirectFlowEstimator` + sensor de
      flujo de gas) — decisión 3. Conectar el estimador elegido en `ReactorApp`.
- [ ] Driver de bombas definitivo (peristáltica vs diafragma) y su calibración real — decisiones 1/2.
- [ ] Pines definitivos (`Pins.h`) y relación del divisor de 12 V (`kRailDividerRatio`).
- [ ] Concentraciones definitivas en la receta por defecto — decisión 6.
- [ ] ΔT respecto a la alimentación con sondas reales — decisión 5.
- [ ] Pantalla física local, si se decide — decisión 7.
- [ ] Pruebas de integración con sensores reales: pH (ADS1115 + sonda), DS18B20, flotador, botones,
      detección de 12 V.
- [ ] Ajustar el modelo de `SimulatedReactor` con datos de una corrida real.
