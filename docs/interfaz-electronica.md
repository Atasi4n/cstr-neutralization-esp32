# Interfaz electrónica (montaje real)

Conexionado del montaje que está armado (2026-12-09): **ESP32 DevKit V1 de 30 pines**, **cuatro módulos de
relé individuales de 5 V**, módulo de pH **PH-4502C** leído por el **ADC interno** y un **DHT11**. Los pines
salen de [`src/config/Pins.h`](../src/config/Pins.h). La revisión del diagrama del armador, con los problemas
que quedan por corregir, está en [problemas-diagrama-electrico.md](problemas-diagrama-electrico.md).

**No hay** en este montaje: interruptor general, detección de los 12 V, botones físicos, flotador, sensor de
CO₂, bomba de aire, ADS1115, MOSFET ni PWM en el ESP32.

---

## 1. Diagrama general

```
 Fuente 12 V ── F1 ──┬── +12 V cargas ──┬── COM relé 1 · NO ──► Bomba A (+) ──┐
 (≥ 8 A)             │                  ├── COM relé 2 · NO ──► Bomba B (+) ──┤  todos los (−) a GND
                     │                  ├── COM relé 3 · NO ──► Agitador (+) ─┤  diodo flyback en
                     │                  └── COM relé 4 · NO ──► Válvula (+) ──┘  cada carga
                     │
                     └── LM2596 12→5 V ──┬── VIN del ESP32 (su regulador da 3.3 V)
                                         ├── VCC de los 4 módulos de relé
                                         └── V+ del módulo de pH

 ESP32 3.3 V ── VCC del DHT11 (pull-up de DATA a 3.3 V)

 GND común: fuente (−), LM2596 (−), ESP32, módulos de relé, módulo de pH, DHT11
```

Sin interruptor general: el equipo se apaga **desenchufando la fuente**. Al volver a enchufar, el firmware
arranca con todos los relés sueltos y en espera.

---

## 2. Alimentación

| Bloque | Componente | Notas |
|---|---|---|
| Fuente | 12 V DC ≥ 8 A | Dimensionar con 1.5 × la suma de bombas, agitador y válvula |
| F1 | Fusible de 10 A | El cable de 12 V debe soportar esa corriente (AWG 16–18) |
| C1 / C2 / TVS | 1000 µF 25 V, 100 nF, SMBJ12A (opcional) | La TVS sirve mientras la fuente no pase de ~13 V |
| LM2596 | Ajustado a **5.0 V**, ≥ 3 A, con C3 470 µF y C4 100 nF | Ajustarlo con multímetro **antes** de conectar nada |

Consumo en 5 V: ESP32 con Wi-Fi ~250 mA (picos de 500 mA), cada relé encendido ~70–80 mA, módulo de pH
5–10 mA. Con los 4 relés: ~0.6 A.

**USB y VIN a la vez:** en la mayoría de las DevKit V1 el 5 V del USB pasa por un diodo, así que se pueden
conectar las dos fuentes. Si la placa no lo tiene, desconectar VIN mientras se programa por USB.

---

## 3. Mapa de pines

Este documento describe el pinout del montaje original. Hay un entorno alternativo para el diagrama
eléctrico: IN1–IN4 en GPIO25/26/27/14. Selecciona `esp32dev-diagram` solo cuando ese sea el cableado
físico. La consola serie informa qué mapa quedó compilado; no mezcles pines de ambos mapas.

| GPIO | Función | Conexión | Notas |
|---|---|---|---|
| 23 | Relé 1 — bomba A | IN del módulo 1 | No es pin de arranque (strapping) |
| 22 | Relé 2 — bomba B | IN del módulo 2 | |
| 21 | Relé 3 — agitador | IN del módulo 3 | |
| 19 | Relé 4 — válvula de salida | IN del módulo 4 | Abierta solo en marcha |
| 34 | pH (ADC1, solo entrada) | Punto medio del divisor 10k/10k desde `Po` | 100 nF de GPIO34 a GND |
| 18 | DHT11 (DATA) | DATA del DHT11 | Open-drain; pull-up a 3.3 V |

Libres: 4, 13, 14, 16, 17, 25, 26, 27, 32, 33, 35, 36, 39. No usar para salidas 0, 2, 5, 12 y 15
(strapping) ni 6–11 (flash). 34–39 son solo entradas.

---

## 4. Esquemas por bloque

### 4.1 Sensor de pH (PH-4502C) → GPIO34

```
 Módulo PH-4502C
 V+ ── 5 V (LM2596)
 G  ── GND                      ← al menos uno de los dos G
 Po ── R 10 kΩ ──┬──────── GPIO34
                 │
              R 10 kΩ   C 100 nF   ← EN PARALELO con la resistencia de abajo (de GPIO34 a GND)
                 │         │
 GND ────────────┴─────────┘
 Do, To: sin conectar
```

- **Por qué el divisor:** `Po` vale ~2.5 V a pH 7 y **sube al bajar el pH** (~0.18 V/pH): ~3.3 V a pH 2.4 y
  ~3.8 V a pH 0. El divisor lo deja en 1.25–1.9 V, dentro del rango lineal del ADC (~0.15–2.45 V) y lejos
  del máximo del pin (~3.6 V). El firmware multiplica por 2 (`kPhDividerFactor`); la calibración con buffers
  absorbe el error de las resistencias.
- **El capacitor va en paralelo, nunca en serie.** En serie bloquea la señal continua y el pin lee ~0 V; el
  firmware lo detecta como "sin lectura" y el panel muestra "pH sin lectura".
- `To` mide la temperatura **de la placa del módulo**, no del líquido: no se usa.
- El ADC interno es menos preciso que uno externo: ~±0.1–0.2 pH. El firmware promedia 32 lecturas y aplica
  una mediana de 9 (picos por burbujas).
- El módulo **no está aislado**: tierras unidas en un solo punto, el cable de `Po` corto y lejos de los cables
  de las bombas, y la corriente de las bombas lejos de la tierra del módulo. Si el pH salta al arrancar una
  bomba, revisar primero los diodos flyback.

### 4.2 DHT11 → GPIO18

```
 3.3 V ──┬── VCC DHT11
         R 10 kΩ (los módulos de 3 pines ya la traen)
 GPIO18 ─┴── DATA DHT11
 GND ─────── GND DHT11
```

- **A 3.3 V, no a 5 V:** la resistencia de pull-up del módulo va a VCC y el GPIO no tolera 5 V.
- Con cable de más de ~1 m, bajar el pull-up a 4.7 kΩ.
- Mide aire y no es sumergible: montarlo fuera del reactor, lejos de vapores y salpicaduras.

### 4.3 Relés → cargas

```
 +12 V ── COM [relé n] NO ──┬──► (+) carga ──┐
                            │                │
                     D 1N4007 / 1N5819        │
                   (cátodo al +, ánodo al −)  │
                            └──── (−) ───────┴── GND 12 V
 NC: sin conectar
```

- **Cada carga recibe el + solo a través de su relé.** Comprobar con el multímetro, sin tensión, que con el
  relé en reposo no hay continuidad entre +12 V y el + de ninguna carga.
- Usar el contacto **NO**: sin señal, la carga queda apagada.
- **Un diodo flyback en los bornes de cada carga** (bombas, agitador y la bobina de la válvula). El diodo del
  módulo de relé protege solo su propia bobina.

---

## 5. Módulos de relé

### 5.1 Nivel de disparo

El firmware asume relés **activos en bajo** (`kRelayActiveLow = true` en `Pins.h`): IN en bajo = relé
encendido, IN en alto = apagado. Al arrancar pone todos en alto (sueltos).

Prueba de banco, con el módulo alimentado a 5 V y **sin cargas**:

1. IN sin conectar: el relé no debe sonar y su LED debe estar apagado.
2. IN a GND: si el relé se activa, es **activo en bajo** (lo que espera el firmware).
3. IN a 3.3 V: si el relé se activa, es activo en alto → poner `kRelayActiveLow = false`.

### 5.2 Señal de 3.3 V con módulos de 5 V (salida open-drain)

Con el módulo alimentado a 5 V, poner la entrada en alto a 3.3 V **no alcanza para soltar** muchos módulos
activos en bajo: por el optoacoplador (o el transistor PNP) sigue circulando corriente y el relé queda
**activado desde el arranque**. Síntoma visto en el montaje (2026-12-09): LED de los relés encendidos desde que
arranca el ESP32 y ningún "clack" al iniciar.

**Solución en el firmware:** con `kRelayActiveLow = true`, los pines de relé son **open-drain**
([`DigitalOut.h`](../src/hal/DigitalOut.h)): encendido = 0 V, apagado = pin suelto (sin corriente por la
entrada). No hace falta cambiar el cableado.

Si aun así algún relé no suelta: módulo con jumper `JD-VCC` (VCC de entradas a 3.3 V y JD-VCC a 5 V) o un
transistor NPN (2N2222, BC337) por canal entre el GPIO y el IN.

**Prueba para confirmar el tipo de módulo** (sin cargas, módulo a 5 V, cable IN desconectado del ESP32):

| Prueba | Resultado | Significa |
|---|---|---|
| IN suelto (sin conectar) | Relé suelto, LED apagado | Normal: el open-drain lo deja así |
| IN a GND | Clack, LED encendido | **Activo en bajo** (`kRelayActiveLow = true`) |
| IN a 3.3 V | Clack, LED encendido | Activo en alto → `kRelayActiveLow = false` |
| IN suelto y el relé sigue activado | — | El LED que se ve es el de alimentación, o el módulo es distinto: revisar la serigrafía |

### 5.3 Válvula ARD-317

NC, 12 V, 300 mA, 1/2". Su presión mínima de trabajo es **0.02 MPa** (~2 m de agua) y el reactor da
~0.001 MPa: **puede no abrir** por gravedad. Probarla con agua antes de la primera corrida. Si no abre o
gotea, se reemplaza por llaves de paso manuales (el relé 4 queda sin uso; el firmware no necesita cambios).

---

## 6. Lista de materiales

| Cant. | Componente | Estado |
|---|---|---|
| 1 | ESP32 DevKit V1, 30 pines (ESP32-WROOM) | ✅ Montado |
| 4 | Módulos de relé individuales de 5 V | ✅ Montados · nivel de disparo **[confirmar]** |
| 1 | Kit pH Hilitand PH0-14 (módulo PH-4502C + electrodo BNC) | ✅ Montado |
| 1 | DHT11 | ✅ Montado |
| 1 | Válvula solenoide ARD-317 (NC, 12 V) | ✅ Montada · **probar con agua** |
| 1 | Llave de paso manual | ⏳ |
| 2 | Bombas de 12 V | ✅ |
| 1 | Motor agitador de 12 V | ✅ |
| 1 | Fuente 12 V ≥ 8 A + fusible 10 A | ✅ |
| 1 | LM2596 ajustado a 5 V | ✅ |
| 2 | Resistencias de 10 kΩ (divisor del pH) | ✅ |
| 1 | Capacitor de 100 nF (GPIO34 a GND, **en paralelo**) | ✅ · verificar conexión |
| 4 | Diodos 1N4007 o 1N5819 (flyback, uno por carga) | ⏳ **Falta en el diagrama** |
| 3 | Soluciones buffer pH 4.00 / 7.00 / 10.00 | ⏳ Para calibrar |
| 1 | Probeta graduada | ⏳ Para medir el caudal de las bombas |

---

## 7. Verificación al energizar (en este orden)

1. **Sin ESP32 ni cargas:** ajustar el LM2596 a 5.0 V.
2. **Solo el ESP32 por USB** con el firmware `sim`: el panel abre en http://192.168.4.1.
3. **Relés sin cargas**, firmware `esp32dev`:
   - Al encender y al pulsar RESET de la placa, **ningún relé debe activarse**.
   - En *Calibración → Bombas*, "Encender bomba" A y luego B: se activa solo su relé y se suelta al terminar.
   - Inicio activa los relés de las bombas, el agitador y la válvula; Pausa suelta bombas y válvula.
4. **pH:** en *Calibración → Sonda de pH*, el voltaje debe estar entre ~2 y ~3 V y cambiar al pasar la sonda
   de buffer 7 a 4 (sube) o a 10 (baja). Si marca "—", revisar el capacitor (en paralelo) y la tierra `G`.
5. **DHT11:** el panel muestra la temperatura ambiente y cambia al calentarlo con la mano.
6. **Válvula con agua:** que abra al iniciar y cierre en pausa. Si no abre, llaves de paso manuales.
7. **Bombas:** calibrar el caudal de cada una con probeta (ver
   [operacion-y-calibracion.md](operacion-y-calibracion.md)).
8. **Nivel con agua:** corrida de prueba solo con agua; ajustar la llave de paso hasta que el nivel se
   estabilice en ~2.5 L.
