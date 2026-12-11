# Interfaz electrónica

Conexionado del montaje: **ESP32 DevKit V1 de 30 pines**, **cuatro módulos de relé individuales de 5 V**,
módulo de pH **PH-4502C** leído por el **ADC interno** y un **DHT11**. Los pines salen de
[`src/config/Pins.h`](../src/config/Pins.h).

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

La tabla muestra el pinout por defecto. El entorno `esp32dev-diagram` usa GPIO25/26/27/14 para IN1–IN4.
La consola serie informa qué pinout quedó compilado.

| GPIO | Función | Conexión | Notas |
|---|---|---|---|
| 23 | Relé 1 — bomba A | IN del módulo 1 | No es pin de arranque (strapping) |
| 22 | Relé 2 — bomba B | IN del módulo 2 | |
| 21 | Relé 3 — agitador | IN del módulo 3 | |
| 19 | Relé 4 — válvula de salida | IN del módulo 4 | Abierta solo en marcha |
| 34 | pH (ADC1, solo entrada) | Punto medio del divisor 10k/10k desde `Po` | 100 nF de GPIO34 a GND |
| 18 | DHT11 (DATA) | DATA del DHT11 | Open-drain; pull-up a 3.3 V |

No usar para salidas 0, 2, 5, 12 y 15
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

- **Cada carga recibe el + solo a través de su relé.**
- Usar el contacto **NO**: sin señal, la carga queda apagada.
- **Un diodo flyback en los bornes de cada carga** (bombas, agitador y la bobina de la válvula). El diodo del
  módulo de relé protege solo su propia bobina.

---

## 5. Módulos de relé

Los módulos son **activos en bajo** (`kRelayActiveLow = true` en `Pins.h`): IN en bajo enciende el relé. Al
arrancar, todos quedan sueltos.

Con el módulo alimentado a 5 V, una señal de 3.3 V no alcanza para soltar el relé. Por eso los pines de relé
son **open-drain** ([`DigitalOut.h`](../src/hal/DigitalOut.h)): encendido = 0 V, apagado = pin suelto.

---

## 6. Lista de materiales

| Cant. | Componente |
|---|---|
| 1 | ESP32 DevKit V1, 30 pines (ESP32-WROOM) |
| 4 | Módulos de relé individuales de 5 V |
| 1 | Kit pH Hilitand PH0-14 (módulo PH-4502C + electrodo BNC) |
| 1 | DHT11 |
| 1 | Válvula solenoide ARD-317 (NC, 12 V) |
| 1 | Llave de paso manual |
| 2 | Bombas de 12 V |
| 1 | Motor agitador de 12 V |
| 1 | Fuente 12 V ≥ 8 A + fusible 10 A |
| 1 | LM2596 ajustado a 5 V |
| 2 | Resistencias de 10 kΩ (divisor del pH) |
| 1 | Capacitor de 100 nF (GPIO34 a GND, **en paralelo**) |
| 4 | Diodos 1N4007 o 1N5819 (flyback, uno por carga) |
| 3 | Soluciones buffer pH 4.00 / 7.00 / 10.00 |
| 1 | Probeta graduada |
