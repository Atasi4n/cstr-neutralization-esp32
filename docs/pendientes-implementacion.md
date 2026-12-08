# Pendientes de implementación

Qué falta para pasar del estado actual (compila, está probado en la PC y con el panel simulado) a un
reactor funcionando, ordenado por prioridad. Para cada punto se indica **qué decisión o dato lo bloquea** y
**dónde se toca el código**. Lo que se debe averiguar de cada componente está en
[especificacion-componentes.md](especificacion-componentes.md).

| # | Tarea | Bloqueada por | Prioridad |
|---|---|---|---|
| 1 | Driver de relés (actuadores todo/nada) | Nivel de disparo y canales del módulo | 🔴 Bloqueante y de seguridad |
| 2 | Lectura del pH | Comprar el ADS1115 (o decidir usar el ADC interno) | 🔴 Bloqueante |
| 3 | Probar `env:sim` en el ESP32 | Nada: solo conectar la placa | 🟠 Se puede hacer ya |
| 4 | Sensor de CO₂ y arquitectura | Decisiones 1 y 3 | 🟠 |
| 5 | Pines y divisor de 12 V definitivos | Montaje del circuito | 🟡 |
| 6 | Receta por defecto y concentraciones | Decisiones 2 y 6 | 🟡 |
| 7 | Pruebas de integración con hardware | 1, 2, 5 | 🟡 |
| 8 | Ajustar `SimulatedReactor` con datos reales | Una corrida real | ⚪ |
| 9 | Pantalla física local | Decisión 7 | ⚪ Opcional |

Las decisiones numeradas son las de [CLAUDE.md §11](../CLAUDE.md). La temperatura está **activada**: falta elegir las sondas y
probarlas (ver §7).

---

## 1. Driver de relés (bloqueante)

**Problema:** hoy todos los actuadores usan [`PwmOutput`](../src/hal/PwmOutput.h): PWM a 20 kHz y
`0 = nivel bajo = apagado`. Con el módulo de relés:

- un relé **no puede seguir un PWM** (vibra y se desgasta), y
- si el módulo es **activo en bajo**, "apagado" (nivel bajo) **enciende** las bombas, también durante el
  arranque.

**Qué implementar:**

1. **`hal/DigitalOut`** (o `RelayOutput`): salida todo/nada con polaridad configurable.
   - Al construirse escribe "apagado" con la polaridad correcta, **antes** de `pinMode(OUTPUT)`
     (`digitalWrite` y luego `pinMode`), para que no haya un pulso al arrancar.
   - La polaridad va como `constexpr bool kRelayActiveLow` en [`Constants.h`](../src/config/Constants.h).
2. **`devices/RelayPump : FlowActuator`**:
   - `setFlowLpm(q)`: se enciende si `q > 0` y reporta `flowLpm()` = **caudal calibrado** (constante).
   - `maxFlowLpm()` = caudal calibrado.
   - `setRawDuty(d)`: se enciende si `d > 0` (para la calibración).
   - Integra los litros igual que `Pump`.
3. **`devices/RelayPower : PowerActuator`** para el agitador: se enciende si `power > 0`.
4. **Calibración todo/nada:** `PumpCalibration` puede seguir sirviendo con `a = caudal`, `b = 0` y
   `minDuty = 1`. El punto de calibración es "encendida N s → X mL" con duty = 100 %. En el panel se
   oculta el campo de duty y el de duty mínimo cuando el firmware informe `relay: true` en `status`/`cal`.
5. **Receta:** el caudal ya no se elige libremente.
   - Opción simple: `ProcessCalculator::validate` exige `|q_receta − q_calibrado| ≤ 5 %` (nuevo error
     `FlowNotAvailable`), y el panel **rellena el caudal** con el calibrado.
   - Si `q_A ≠ q_B`: avisar en la vista previa y calcular la concentración de bicarbonato que neutraliza
     ([NaHCO₃] = 3·[cítrico]·Q_A/Q_B), o usar cálculos por bomba en `ProcessPlan`.
6. **`ReactorApp`:** cambiar `PwmOutput`, `Pump` y `Stirrer` por las clases nuevas (cambio de pocas líneas,
   como prevé la arquitectura).
7. **Pruebas:** agregar a `test/fakes` un actuador de relé y casos en `test_state_machine` (arranque
   apagado, Pausa apaga, Falla apaga).

**Opción no recomendada:** modular el relé con una ventana lenta (p. ej. 30 s encendido/apagado
proporcional) para bajar el caudal. Funciona si la ventana es mucho menor que τ, pero cada ciclo son dos
maniobras: con 100 000 maniobras de vida, a 2 por minuto el relé dura ~800 h de bombeo. Si se necesita
caudal variable, conviene volver a **MOSFET + PWM** (lo que el firmware ya hace).

**Dato que falta:** el nivel de disparo y el número de canales
([prueba de banco](interfaz-electronica.md#53-prueba-de-banco-sin-bombas)).

## 2. Lectura del pH (bloqueante)

- **Con ADS1115 (recomendado):** el código ya está (`Ads1115Adc` + `PhSensor`). Falta comprarlo, cablear el
  divisor 22k/33k ([esquema](interfaz-electronica.md#44-sensor-de-ph--divisor--ads1115)) y calibrar con
  buffers. No hay que tocar el código.
- **Con ADC interno (alternativa):** hay que escribir `devices/AnalogPhSensor : CalibratedPhProbe`:
  - `analogReadMilliVolts` en un pin de **ADC1** (34, 35 o 39; el ADC2 no funciona con Wi-Fi);
  - promedio de 16–64 lecturas y luego el mismo `MedianFilter` + `PhCalibration`;
  - cambiar una línea en `ReactorApp`.

  Va en contra de la regla de CLAUDE.md §8 ("No usar el ADC interno para pH"): habría que aceptar la
  excepción y documentarla.
- **Confirmar el módulo** (pinout y V/pH), según [especificacion-componentes.md §3](especificacion-componentes.md#3-sensor-de-ph).

## 3. Probar `env:sim` en un ESP32 (se puede hacer ya)

Con la placa por USB y nada más conectado:

- [ ] `uploadfs` + `upload` del entorno `sim`; el AP aparece y el panel carga en 192.168.4.1.
- [ ] Inicio, Pausa, Stop y Reset desde la web; el gráfico avanza.
- [ ] Varias pestañas o celulares a la vez: todos reciben el estado y el historial.
- [ ] Calibración de bombas y de pH (sonda simulada en buffers) → reiniciar la placa → **la calibración
      persiste** (NVS).
- [ ] La receta aplicada persiste tras reiniciar.
- [ ] CSV de corrida: se descarga; tras 11 corridas se conservan 10.
- [ ] Inyección de fallas: nivel alto, sin 12 V, pH muerto.
- [ ] Una hora de corrida sin reinicios (monitor serie) y con el heap estable.

## 4. Sensor de CO₂ y arquitectura

Bloqueado por elegir el modelo y la arquitectura (A barrido / B flujo directo). Luego:

1. **`hal/UartPort`** (envoltorio de `HardwareSerial` en GPIO16/17), no bloqueante.
2. **Driver del modelo** (p. ej. `devices/Mhz16Sensor : GasSensor`): pide la lectura cada N ms, parsea la
   respuesta y verifica el checksum. `healthy()` es falso durante el calentamiento.
3. **Arquitectura A:** `SweepEstimator` (ya implementado) + bomba de aire en relé; el flujo de aire sale de
   la receta.
   **Arquitectura B:** driver del sensor de flujo (`GasFlowSensor`) + `DirectFlowEstimator` (ya implementado).
4. **`ReactorApp`:** asignar `co2Sensor_` y `co2Estimator_` en la rama real (hoy son `nullptr`) y compilar
   con `-DREACTOR_CO2=1` (hoy desactivado). Con eso se activan automáticamente la falla `Co2Stale`, la bomba de
   aire, el gráfico y la eficiencia en el panel.
5. Si la arquitectura es B, la bomba de aire y el canal 4 del relé sobran.

## 5. Pines y divisor de 12 V

- [`Pins.h`](../src/config/Pins.h): confirmar con el cableado real. Mover la UART del CO₂ si la placa fuera
  WROVER.
- [`Constants.h`](../src/config/Constants.h): `kRailDividerRatio` con las resistencias montadas. Para
  verificarlo, compara el campo `railV` del mensaje `status` (WebSocket) con el multímetro.
- `kStirrerPower` deja de tener efecto con un relé (cualquier valor > 0 = encendido).

## 6. Receta por defecto

[`Recipe.h`](../src/core/Recipe.h) hoy usa 0.25 L/min, 1800 s, 0.05 M / 0.15 M y un botellón de 19 L. Con
relés, el caudal por defecto debe ser el de las bombas compradas. Las concentraciones definitivas son la
decisión 6.

## 7. Pruebas de integración con hardware

En el orden de [interfaz-electronica.md §7](interfaz-electronica.md#7-verificación-al-energizar-en-este-orden):

- [ ] Arranque y reset sin pulsos en los relés.
- [ ] ADS1115 detectado; voltaje de pH coherente en los buffers 4/7/10; ruido con las bombas encendidas
      (< 0.05 pH).
- [ ] DS18B20: el log informa las sondas detectadas; asignar roles en el panel y comprobar T y ΔT con un
      termómetro de referencia.
- [ ] Flotador: nivel alto y cable cortado → Falla.
- [ ] Interruptor general → "sin 12 V" y bloqueo del inicio; durante una corrida → Falla.
- [ ] Botones físicos: Inicio; Pausa la 1ª vez, Stop la 2ª.
- [ ] Calibración real de ambas bombas con probeta.
- [ ] Corrida corta con agua (sin reactivos) y luego una corrida real con indicador.

## 8. Ajustar el modelo simulado

Con el CSV de una corrida real: ajustar en `SimulatedReactor` la pendiente de pH alrededor de la
equivalencia, el retraso del CO₂ y el ruido. No es necesario para operar.

## 9. Pantalla física local (opcional)

Si se decide (decisión 7): un `LocalDisplay` (OLED I2C SSD1306 en el mismo bus que el ADS1115) que lea el
mismo `Sample` cada 1 s. Ningún objeto nuevo debe tocar actuadores.

---

## Mantener la documentación al día

Cuando se cierre un punto:

1. Marca el ítem en [CLAUDE.md §12](../CLAUDE.md).
2. Completa la ficha en [especificacion-componentes.md](especificacion-componentes.md).
3. Si cambian pines o conexiones, actualiza [interfaz-electronica.md](interfaz-electronica.md).
