# cstr-neutralization-esp32

Firmware para un **reactor químico continuo (CSTR) de neutralización** ácido cítrico + bicarbonato de sodio,
con col morada como indicador de color. Corre en un **ESP32**, en **C++ con el framework de Arduino**,
compilado con **PlatformIO en VS Code**. Diseño **orientado a objetos**.

> Idioma del proyecto: español (comentarios, docs, UI del panel). Identificadores de código en inglés.

---

## 1. Descripción del sistema (montaje real, 2026-12-09)

- Contenedor con **2.5 L de agua destilada** al inicio (volumen útil). Recipiente total recomendado 4–5 L.
- **Dos bombas de velocidad fija** por relé: bomba A = ácido cítrico (+ indicador), bomba B = bicarbonato.
  **El ESP32 solo las prende y apaga**: no hay PWM, MOSFET ni potenciómetros. Su caudal se **mide a mano**
  (calibración simple: N segundos → mL recogidos) y puede ser distinto entre A y B.
- **Agitador** (motor) por relé, todo/nada.
- **Salida de líquido**: **válvula solenoide** por relé que el firmware abre **solo en `Running`**, en serie con
  una **llave de paso manual** que fija el caudal (no hay rebose ni tercera bomba). Cae a un **botellón
  abierto** (≥ 19 L). Válvula actual: ARD-317 (ver §1.1).
- **Sensores**: pH (módulo PH-4502C por el **ADC interno**, GPIO34) y temperatura con un **DHT11** (mide aire).
  **No hay** flotador de nivel, detección de 12 V, sensor de CO₂ ni botones físicos.
- **Panel de control** web servido por el ESP32 (Access Point): gráfico de **pH vs tiempo**, temperatura,
  estado de válvula y agitador, receta, calibraciones y descarga de CSV. **Es el único control**: los botones
  físicos se descartaron.
- **Sin interruptor general**: se apaga desenchufando la fuente.
- La corrida se configura por **tiempo de bombeo** (receta); el caudal lo fijan las bombas.

### 1.1 Componentes

| Elemento | Modelo / decisión | Notas |
|---|---|---|
| Placa | **ESP32 DevKit V1** (30 pines, ESP32-WROOM) | Entradas de 3.3 V |
| Relés | **Módulos de relé individuales de 5 V** (Bestep), 4 canales en total | Activos en **bajo** (`kRelayActiveLow`, confirmar). Con 3.3 V en IN verificar que suelten |
| pH | **Kit Hilitand PH0-14 = módulo PH-4502C** + electrodo BNC (reemplaza al MTLAB SB26) | 5 V, pines `To Do Po G G V+`, ~2.5 V a pH 7, la salida **sube al bajar el pH** (~0.18 V/pH): ~3.3 V a pH 2.4, ~3.8 V a pH 0. `To` mide la placa, no el líquido |
| Lectura de pH | **ADC interno, GPIO34** con divisor **10k/10k** (`kPhDividerFactor = 2`) + **100 nF de GPIO34 a GND (en paralelo)** | Decisión del armador. Precisión ~±0.1–0.2 pH. Un capacitor **en serie** bloquearía la señal (0 V) |
| Temperatura | **DHT11** (GPIO18), un solo punto (rol `Reactor`), ±2 °C | Mide aire, no es sumergible. Módulo a 3.3 V |
| Válvula de salida | **ARD-317** (NC, 12 V, 300 mA, 1/2") **por ahora** | Pide ≥ 0.02 MPa (servoasistida); el reactor da ~0.001 MPa. Si no abre al probar con agua → **llaves de paso manuales** y el relé queda sin uso |
| Bombas A y B | 12 V, velocidad fija | Caudal medido a mano |
| Agitador | Motor de 12 V | Todo/nada |

**Descartado en este montaje** (código borrado; ver git si vuelve): sensor de CO₂ y su medición (estimadores
de barrido / flujo directo, bomba de aire), ADS1115, detección del riel de 12 V, flotador, botones físicos,
PWM de bombas y calibración por duty, sondas DS18B20.

---

## 2. Química y números del proceso

**Reacción:** C₆H₈O₇ + 3 NaHCO₃ → Na₃C₆H₅O₇ + 3 H₂O + 3 CO₂

Con caudales iguales, la neutralización exacta exige **[NaHCO₃] = 3 × [ácido cítrico]** en las alimentaciones.
**Con bombas de velocidad fija los caudales pueden diferir**: el panel calcula la **relación estequiométrica**
`(C_bic·Q_B) / (3·C_cit·Q_A)` (1 = equivalencia) y avisa si Q_A y Q_B difieren más de 5 %. Para compensar,
ajustar las concentraciones.

Concentraciones propuestas (a confirmar):

| Alimentación | Concentración | Masa por litro |
|---|---|---|
| Ácido cítrico | 0.05 M | 9.6 g/L anhidro (192.12 g/mol) / 10.5 g/L monohidrato (210.14 g/mol) |
| NaHCO₃ | 0.15 M | 12.6 g/L (84.01 g/mol) |

**pH esperado (estimaciones):**
- Inicio (agua destilada): ~5.5–6, lectura inestable (baja conductividad) → normal.
- Exceso de ácido: ~2.4 → col morada **roja**.
- Equivalencia: **~6.3** (no 7; tampón CO₂ disuelto/citrato) → **violeta**. Si el CO₂ escapa, sube a ~7.5–8.
- Exceso de bicarbonato: ~7.5–8.3 → **azul / verde azulado**.

**Temperatura:** el efecto térmico es **mínimo (~−0.1 a −0.3 °C)**, muy por debajo de la exactitud del DHT11
(±2 °C). La temperatura se muestra y se usa para compensar la pendiente del pH (Nernst).

**Indicador:** debe ir **en la alimentación** (preferible en la de ácido cítrico; las antocianinas se degradan en
medio alcalino). Si solo está en el agua inicial, se lava: queda e^(−t/τ) (5 % tras 3τ).

**CO₂:** se sigue generando (0.075 mol por litro de efluente con 0.05/0.15 M) aunque no se mida: ventilar el
aula y **no cerrar herméticamente** el reactor sin salida de gas.

---

## 3. Hidráulica

- Tiempo de residencia: **τ = V / (Q_A + Q_B)**.
- Concentración en el reactor tras el arranque ∝ (1 − e^(−t/τ)); ~95 % en 3τ, ~99 % en 5τ.
- **Llegar a estado estable consume siempre 3–5 volúmenes de reactor (7.5–12.5 L de efluente) sin importar el
  caudal**; el caudal solo cambia el tiempo.

| Q total | τ | 3τ |
|---|---|---|
| 0.2 L/min | 12.5 min | 37 min |
| 0.5 L/min | 5 min | 15 min |
| 2 L/min | 1.25 min | 3.8 min |
| 4 L/min | 0.6 min | 1.9 min |

- Nivel: salida por gravedad por la válvula y la llave de paso → **autorregulado** (más nivel = más caudal de
  salida). Ajustar la llave con agua para que el nivel quede en ~2.5 L; si el volumen real difiere, el τ
  calculado no coincide. **Sin flotador nada detecta un desborde.**
- El panel calcula **consumo por reactivo y efluente total** antes de iniciar y **bloquea el inicio** si supera
  el 90 % del botellón o si falta calibrar alguna bomba.

---

## 4. Arquitectura del firmware

Capas; cada una solo conoce a la de abajo. **La lógica de dominio no incluye `Arduino.h`** (se prueba en la PC).

| Capa | Responsabilidad | Clases |
|---|---|---|
| HAL | Envolver periféricos del ESP32 | `DigitalOut` (relés), `AnalogIn` (ADC1) |
| Dispositivos | Sensores/actuadores en unidades físicas | `Pump` (relé + `PumpCalibration`), `Stirrer`, `RelayValve`, `PhSensor`, `PhCalibration`, `CalibratedPhProbe`, `CalibrationBook`, `Dht11Sensor` |
| Dominio | Reglas del proceso | `ReactorController`, `SafetyMonitor`, `ProcessCalculator`, `Recipe`, `Commands.h`, `Interfaces.h`, `FaultFlags.h` |
| Interfaz | Entradas/salidas de usuario | `WebPanel`, `PanelJson`, `CommandQueue` |
| Infraestructura | Datos y persistencia | `Sample`, `DataLogger`, `SettingsStore`, `MedianFilter<N>`, `PeriodicTimer`, `JsonWriter`, `Dht11Decoder` |

`ReactorApp` compone todo con **inyección de dependencias por constructor**; `main.cpp` solo llama
`app.begin()` / `app.update()`.

### Interfaces (`src/core/Interfaces.h`)
`Sensor` (`begin`, `update` que **nunca bloquea**, `healthy`), `PhProbe` (`ph`, `calibrated`), `TemperatureProbes` (+
`NoTemperatureProbes`), `PumpActuator` (`start/stop/running`, `flowLpm` = caudal calibrado si está
encendida, `ratedFlowLpm`, `dispensedLiters`), `ValveActuator`, `SwitchActuator` (agitador).

### Responsabilidades clave
- **`Pump`**: relé + `PumpCalibration` (un número: L/min). Integra el caudal para `dispensedLiters()`.
- **`PumpCalibration`**: `fromCollected(mL, s)` → L/min. Sin calibrar = 0 → el inicio se bloquea.
- **`PhSensor`**: `AnalogIn` (promedio de 32 lecturas `analogReadMilliVolts`) × factor del divisor → mediana
  de 9 → `PhCalibration` de 2–3 puntos (buffers 4/7/10) → compensación de Nernst con el DHT11 (25 °C sin
  lectura). Pin < 0.05 V = sin lectura (módulo sin alimentar o capacitor en serie).
- **`Dht11Sensor`**: sin bloquear: baja la línea, un `esp_timer` la suelta a los 20 ms, una ISR guarda los
  flancos de bajada y un `update()` posterior decodifica (`util/Dht11Decoder.h`, probado en native). Cada 2 s.
- **`RelayValve`** / **`Stirrer`**: un relé cada uno sobre `DigitalOut` (polaridad `kRelayActiveLow`).
- **`DigitalOut`**: con relés activos en bajo usa **open-drain** (apagado = pin suelto). En push-pull, el 3.3 V
  no soltaba los módulos de 5 V: quedaban activados desde el arranque (visto en el montaje, 2026-12-09).
- **`ProcessCalculator`**: τ, efluente, consumo y gramos por reactivo, **relación estequiométrica** y
  **desbalance de caudales**; validación (campos → bombas calibradas → botellón).
- **`SafetyMonitor`**: `FaultFlags`: sonda de pH sin calibración (`PhNotCalibrated`, inmediata); pH calibrado
  pero sin lectura válida > 10 s (`PhStale`; el contador arranca al haber calibración); efluente ≥ 90 % del
  botellón (`EffluentFull`).
- **`ReactorController`**: única fuente de verdad y **único objeto que mueve actuadores**.
- **`CommandQueue`**: `xQueue` estático de FreeRTOS. **Obligatoria**: los callbacks de AsyncWebServer corren en
  otra tarea; nunca llaman al controlador, solo `push()`.
- **`WebPanel`**: modo **Access Point**, `AsyncWebServer` + `AsyncWebSocket`. Sirve `index.html`, `app.js`,
  `chart.umd.min.js.gz` desde **LittleFS** (sin CDN). JSON 1 Hz; al conectar, estado + historial.
- **`Sample`**: t, tiempo bombeado, pH, T reactor (y T alim. A/B, vacías), caudales A/B, estado, fallas.
- **`DataLogger`**: buffer circular en RAM (~600 muestras = 10 min) + CSV por corrida en LittleFS.
- **`SettingsStore`**: NVS, namespaces `pump` (`a_lpm`, `b_lpm`), `ph`, `recipe`, `run`.

### Receta (`Recipe`)
Duración de bombeo (s), concentraciones de alimentación (M), capacidad del botellón (L). **Sin caudal**: es el
de la calibración de cada bomba. Se puede guardar antes de calibrar las bombas; el inicio queda bloqueado.

---

## 5. Máquina de estados (`ReactorController`)

`enum class State { Idle, Running, Paused, Stopped, Fault, Calibrating, Manual }` + `onEnter()`/`onExit()`.

| Estado | Evento | Siguiente | Acción |
|---|---|---|---|
| Idle | `Start` (receta válida y bombas calibradas) | Running | Válvula abierta, bombas y agitador ON |
| Running | `PauseStop` | Paused | Bombas OFF y válvula cerrada; agitador y registro siguen; cronómetro congelado |
| Paused | `Start` | Running | Reanuda |
| Paused | `PauseStop` | Stopped | Fin de corrida |
| Running | tiempo de bombeo ≥ duración | Stopped | Fin normal (válvula cerrada) |
| Running / Paused / Stopped | falla | Fault | Todo OFF inmediatamente (válvula cerrada) |
| Stopped / Fault | `Reset` (falla resuelta) | Idle | Operador confirmó vaciado y rellenado |
| Idle | `CalibratePump` (A o B, N s) | Calibrating | Solo esa bomba ON, válvula cerrada (se recoge en probeta); vuelve a Idle; `PauseStop` aborta |
| Idle / Manual | `ManualSet` (máscara de relés, on/off) | Manual | Prueba de componentes: cada relé por separado (la válvula no acompaña a las bombas). Vuelve a Idle al apagar el último, con `PauseStop` o tras 10 min sin `ManualSet` |

- La duración cuenta **tiempo de bombeo**, no tiempo de reloj.
- En `Stopped` el registro y el agitador siguen ~2 min.
- Orden en cada `update()`: **1) seguridad → 2) comandos de la cola → 3) lógica del estado**.
- **Fallas en `Idle`** no pasan a `Fault`: solo bloquean el inicio. **En `Calibrating` y `Manual`** se ignoran
  (no hay corrida y el pH puede no estar calibrado aún).
- **`Reset` ignora `EffluentFull`**: Reset = el operador vació el botellón; los totales vuelven a cero.
- **Modo prueba** (`SetTestMode`, solo en `Idle`, **no persiste**: se apaga al reiniciar): el controlador
  ignora las fallas de pH (`kPhFaultBits`: `PhStale` y `PhNotCalibrated`) para iniciar, correr y hacer Reset.
  Sirve para probar bombas, válvula y agitador sin la sonda calibrada. `EffluentFull` sigue actuando.
  `blockingFaults()` = fallas que cuentan; `activeFaults()` = todas (van al CSV).

---

## 6. Ejecución

**Superloop cooperativo** con `PeriodicTimer` basado en `millis()`:

| Cada | Qué |
|---|---|
| 10 ms | `controller.update()` |
| 100 ms | `update()` de bombas (integración) y sensores (cada uno maneja su ritmo) |
| 1 s | Armar `Sample`, `DataLogger.append()`, `WebPanel.broadcast()` |

Única concurrencia real: la tarea de AsyncTCP → aislada con `CommandQueue` + snapshot protegido con spinlock.

---

## 7. Reglas de código (obligatorias)

- **Nada de `delay()`** ni lecturas bloqueantes en el loop (el promedio del ADC tarda ~0.5 ms: aceptable).
- **Nada de `String`** ni `new`/`malloc` en el loop. Objetos estáticos creados una vez en `ReactorApp`.
- **Solo `ReactorController` toca actuadores.** El panel solo empuja `Command`s.
- Dominio (`src/core/`, `src/util/`) **sin dependencias de Arduino** → compila en `env:native`.
- pH por el **ADC interno solo en ADC1** (GPIO32–39): **ADC2 no funciona con Wi-Fi activo**.
- Salidas fuera de pines strapping (0, 2, 5, 12, 15) para que nada arranque al encender. Diodo flyback en cada
  carga (bombas, agitador, válvula).
- Al arrancar el firmware: **todos los relés sueltos** y estado `Idle`.
- Usar `SIMULATION` (`env:sim`) para desarrollar sin hardware: `SimulatedReactor` implementa el pH con el
  modelo CSTR (solo entra líquido con la válvula abierta) y el DHT11; las bombas valen 0.25 L/min por defecto.

---

## 8. Mapa de pines (montaje real, `src/config/Pins.h`)

| Función | GPIO |
|---|---|
| Relé 1 — bomba A | 23 |
| Relé 2 — bomba B | 22 |
| Relé 3 — agitador | 21 |
| Relé 4 — válvula de salida | 19 |
| pH (Po por divisor 10k/10k, ADC1) | 34 |
| DHT11 (DATA) | 18 |

Libres: 25, 26, 27, 32, 33, 35, 36, 39, 4, 13, 14, 16, 17.

---

## 9. Estructura y herramientas

```
cstr-neutralization-esp32/
├── CLAUDE.md, README.md
├── docs/         instalacion, interfaz-electronica, especificacion-componentes,
│                 pendientes-implementacion, operacion-y-calibracion, problemas-diagrama-electrico
├── platformio.ini
├── src/
│   ├── main.cpp, ReactorApp.h/.cpp
│   ├── config/   Pins.h, Constants.h, Features.h, Network.h
│   ├── hal/      DigitalOut, AnalogIn
│   ├── devices/  Pump, PumpCalibration, Stirrer, RelayValve, PhSensor, PhCalibration,
│   │             CalibratedPhProbe, CalibrationBook, Dht11Sensor
│   ├── core/     ReactorController, SafetyMonitor, ProcessCalculator, Recipe, Commands.h,
│   │             Interfaces.h, FaultFlags.h
│   ├── comm/     WebPanel, PanelJson, CommandQueue
│   ├── data/     DataLogger, SettingsStore, Sample.h
│   ├── sim/      SimulatedReactor, SimFaults.h (solo con -DSIMULATION y en native)
│   └── util/     MedianFilter.h, PeriodicTimer.h, JsonWriter.h, Dht11Decoder.h
├── data/         index.html, app.js, componentes.html/.js, chart.umd.min.js.gz   (→ LittleFS)
├── test/         test_state_machine/, test_calculator/, test_calibration/, test_panel_sim/, test_dht11/
└── tools/        panel-mock.mjs (panel sin ESP32)
```

Entornos PlatformIO:
- `esp32dev`: firmware real. Plataforma **pioarduino** (Arduino core 3.x), LittleFS, C++17, `huge_app.csv`.
- `sim`: igual + `-DSIMULATION`.
- `native`: pruebas Unity en la PC (en Windows requiere gcc de MSYS2/MinGW-w64 en el PATH).

Librerías: ArduinoJson 7, ESP32Async/AsyncTCP, ESP32Async/ESPAsyncWebServer. Versiones fijadas en
`platformio.ini`. **Ojo:** compilar con PlatformIO puede sobrescribir `.gitignore`; restaurarlo con git.

Comandos: `pio run`, `pio run -t upload`, `pio device monitor`, `pio run -t uploadfs` (sube `data/`),
`pio test -e native`, `node tools/panel-mock.mjs` (panel en http://localhost:8080).

---

## 10. Decisiones pendientes

1. **Válvula**: confirmar con agua si la ARD-317 abre; si no, llaves de paso manuales.
2. **Concentraciones** definitivas de las alimentaciones (y su ajuste si Q_A ≠ Q_B).
3. **Nivel de disparo** de los relés (`kRelayActiveLow`) y que suelten con 3.3 V.
4. Correcciones de cableado del diagrama (ver `docs/problemas-diagrama-electrico.md`): diodos flyback,
   +12 V solo por el relé, tierra del módulo de pH, capacitor en paralelo.

---

## 11. Estado de la implementación

`esp32dev` y `sim` compilan; **69 pruebas** pasan en `env:native`; el panel está probado contra
`tools/panel-mock.mjs`. **Nada probado aún en un ESP32 real.**

### Decisiones de implementación

- **Bits de falla**: `PhStale` (bit 1), `EffluentFull` (bit 4) y `PhNotCalibrated` (bit 5). Los bits 0, 2 y
  3 (flotador, CO₂, 12 V) quedan libres sin renumerar, para que la columna `faults` de los CSV viejos
  signifique lo mismo.
  `SimFault` solo tiene `PhDead` (bit 2).
- **Comandos de configuración** (`PumpCalSet`, `PumpCalClear`, `PhCal*`) viajan por la MISMA cola;
  `ReactorController` los acepta solo en `Idle`, los reenvía a `ConfigHandler` (`ReactorApp`: NVS +
  calibraciones) y revalida la receta (un caudal nuevo cambia el efluente previsto).
- **Válvula de salida**: la abre/cierra `ReactorController` junto con las bombas (`pumpsOn`/`pumpsOff`).
- **Particiones `huge_app.csv`**: 3 MB de app, ~900 KB de LittleFS, **sin OTA**.
- **Corridas**: un CSV por corrida en `/runs/run_NNNN.csv` (número persistente en NVS); se conservan 10.
  Columnas: `t_s,pumped_s,ph,t_reactor_c,t_feed_a_c,t_feed_b_c,flow_a_lpm,flow_b_lpm,state,faults`.
- **JSON del panel** con `JsonWriter` (snprintf sobre buffer fijo, sin heap). ArduinoJson solo para parsear
  los POST.
- **Temperatura opcional** (`Features.h`, `REACTOR_TEMPERATURE`, por defecto **1**): con 0 no se compila
  `Dht11Sensor`, el pH se compensa a 25 °C y el panel oculta lo marcado `.tempOnly`.
- **Simulación oculta en el build real**: sin `SIMULATION` no se registran `/api/sim/*`, el status lleva
  `sim: false` y sin `simCtl`, y el panel oculta lo marcado `.simOnly` y la insignia SIMULACIÓN.

### API del panel

WebSocket `/ws`: `status` (1 Hz; incluye `relays {a,b,stirrer,valve}` y, en `Manual`, `manualS`), `cal` (cada 2 s y
al cambiar), `history` (al conectar, `[t, pumped, pH, tR]`). Páginas: `index.html` (panel) y `componentes.html`
(prueba de componentes, con su `componentes.js`).
REST: `GET/POST /api/recipe`, `POST /api/recipe/preview` (`valid` = se puede iniciar, `applicable` = se puede
guardar), `POST /api/cmd/{start,pause,reset}`, `POST /api/cmd/testmode {on}`,
`POST /api/manual {relays: ["a","b","stirrer","valve"] | "all", on}` (prueba de componentes), `GET /api/run.csv`,
`GET /api/runs`, `GET /runs/<archivo>`,
`POST /api/cal/pump/run {pump, seconds}`, `POST /api/cal/pump/save {pump, seconds, ml}`,
`POST /api/cal/pump/clear {pump}`, `POST /api/cal/ph/{capture,save,clear}`,
solo simulación: `POST /api/sim/fault {fault: "phDead"}`, `POST /api/sim/buffer`.

### Pendiente

- [ ] Probar `env:sim` en un ESP32 (solo USB): Wi-Fi, panel, cola, CSV, calibraciones y NVS.
- [ ] Probar con hardware: relés (sin carga primero), lectura de pH por GPIO34 con buffers 4/7/10, DHT11 con
      Wi-Fi activo, válvula ARD-317 con agua, calibración de bombas con probeta, ajuste de la llave de paso.
- [ ] Ajustar `kPhAdcSamples` / mediana si el pH sale ruidoso.
- [ ] Ajustar el modelo de `SimulatedReactor` con datos de una corrida real.
