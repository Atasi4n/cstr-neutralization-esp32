# Pendientes de implementación

Qué falta para pasar del estado actual (firmware adaptado al montaje real, compila, probado en la PC y con el
panel simulado) a un reactor funcionando. Ordenado por prioridad.

| # | Tarea | Bloqueada por | Prioridad |
|---|---|---|---|
| 1 | Correcciones de cableado del diagrama | Armador del circuito | 🔴 Antes de energizar con cargas |
| 2 | Probar `env:sim` en el ESP32 | Nada: solo conectar la placa | 🟠 Se puede hacer ya |
| 3 | Pruebas con hardware (relés, pH, DHT11, válvula, bombas) | 1 | 🟠 |
| 4 | Concentraciones definitivas | Caudales medidos de las bombas | 🟡 |
| 5 | Ajustar `SimulatedReactor` con datos reales | Una corrida real | ⚪ |

**Resuelto con la adaptación al montaje real (2026-12-09):** driver de relés (`DigitalOut`, `Pump`,
`Stirrer`, `RelayValve`), calibración simple de bombas, lectura de pH por el ADC interno (`AnalogIn` +
`PhSensor`), pines del montaje, DHT11. **Descartado:** CO₂ (sensor, arquitectura, bomba de aire), ADS1115,
detección de 12 V, botones físicos, flotador, interruptor general.

---

## 1. Correcciones de cableado

Detalle en [problemas-diagrama-electrico.md](problemas-diagrama-electrico.md):

- [ ] Diodo flyback en cada carga (bombas, agitador, válvula).
- [ ] El + de cada carga solo a través de COM–NO de su relé.
- [ ] Al menos un pin `G` del módulo de pH a GND.
- [ ] Capacitor de 100 nF de GPIO34 a GND **en paralelo** (en serie el pH lee 0 V).

## 2. Probar `env:sim` en un ESP32

Con la placa por USB y nada más conectado:

- [ ] `uploadfs` + `upload` del entorno `sim`; el AP aparece y el panel carga en 192.168.4.1.
- [ ] Inicio, Pausa, Stop y Reset desde la web; el gráfico avanza.
- [ ] Varias pestañas o celulares a la vez: todos reciben el estado y el historial.
- [ ] Calibración de bombas (mL en N s) y de pH (sonda simulada en buffers) → reiniciar la placa → **las
      calibraciones persisten** (NVS).
- [ ] La receta aplicada persiste tras reiniciar.
- [ ] CSV de corrida: se descarga; tras 11 corridas se conservan 10.
- [ ] Una hora de corrida sin reinicios (monitor serie) y con el heap estable.

## 3. Pruebas con hardware

En el orden de [interfaz-electronica.md §7](interfaz-electronica.md#7-verificación-al-energizar-en-este-orden):

- [ ] Arranque y RESET sin pulsos en los relés; cada relé suelta con 3.3 V en IN. Si el disparo es en alto,
      cambiar `kRelayActiveLow` en [`Pins.h`](../src/config/Pins.h).
- [ ] pH por GPIO34: voltaje coherente en buffers 4/7/10 (~3.0 / 2.5 / 2.0 V del módulo); ruido con las
      bombas encendidas. Si es mucho, subir `kPhAdcSamples` en [`Constants.h`](../src/config/Constants.h) o el
      tamaño de la mediana en [`PhSensor.h`](../src/devices/PhSensor.h).
- [ ] DHT11: lectura estable cada 2 s con Wi-Fi activo (`Dht11Sensor::errorCount()` en el log).
- [ ] Válvula ARD-317 con agua: abre en marcha y cierra en pausa. Si no abre (pide ≥ 0.02 MPa), llaves de
      paso manuales; el firmware no cambia.
- [ ] Calibración real de ambas bombas con probeta; anotar si Q_A ≠ Q_B.
- [ ] Ajuste de la llave de paso con agua: nivel estable en ~2.5 L.
- [ ] Corrida corta con agua (sin reactivos) y luego una corrida real con indicador.

## 4. Concentraciones definitivas

La receta por defecto ([`Recipe.h`](../src/core/Recipe.h)) usa 30 min, 0.05 M / 0.15 M y un botellón de 19 L.
Con los caudales medidos:

- Verificar que el efluente (Q_A + Q_B) × duración entre en el 90 % del botellón.
- Si Q_A ≠ Q_B, ajustar [NaHCO₃] = 3 · [cítrico] · Q_A / Q_B para que la relación estequiométrica del panel
  dé 1.

## 5. Ajustar la simulación

Con el CSV de una corrida real, comparar el pH medido con el de `SimulatedReactor` (constantes del modelo de
pH en [`SimulatedReactor.cpp`](../src/sim/SimulatedReactor.cpp)) y ajustar si hace falta.
