# Interfaz electrónica

Conexionado del ESP32 con los sensores, el módulo de relés y la alimentación. Los valores marcados
**[confirmar]** dependen de componentes que aún no están definidos (ver
[especificacion-componentes.md](especificacion-componentes.md)).

> ⚠️ **Antes de conectar los relés** lee la [sección 5](#5-módulo-de-relés). Con el firmware actual (salidas
> PWM, apagado = nivel bajo) un módulo de relés **activo en bajo encendería las bombas al arrancar**.

---

## 1. Diagrama de bloques

```
                         ┌──────────────────────────────── 12 V ACTUADORES ──────────────────────────────┐
 Fuente 12 V ──┬─ Fusible F1 ── Interruptor ──┬── COM relé 1 ── NO ──► Bomba A (+) ─┐                    │
 (enchufe)     │               general S1     ├── COM relé 2 ── NO ──► Bomba B (+) ─┤                    │
               │                              ├── COM relé 3 ── NO ──► Agitador (+) ─┤  todos los (−)     │
               │                              ├── COM relé 4 ── NO ──► Bomba aire (+)┤  a GND 12 V        │
               │                              └── Divisor 100k/22k ──► GPIO36 (detección de 12 V)        │
               │                                                                                          │
               └─ Conversor buck 12→5 V ──┬── VIN ESP32 (el regulador de la placa da 3.3 V)               │
                  (antes del interruptor) ├── Módulo de relés (bobinas, JD-VCC)                           │
                                          ├── Módulo de pH (V+)                                           │
                                          └── Sensor de CO₂ (si es de 5 V)                                │
                                                                                                          │
 ESP32 3.3 V ──┬── ADS1115 (VDD) ◄── I2C ──► ESP32 21/22        Sonda pH ─BNC─► Módulo pH ─Po─► divisor ─► ADS1115 A0
               ├── Módulo de relés (VCC del optoacoplador, si es activo en bajo)
               └── Pull-ups externos (flotador)

 GND común: fuente 12 V (−), buck (−), ESP32 GND, ADS1115, módulo de pH, módulo de relés
```

**Idea clave:** el interruptor general **S1 corta solo los 12 V de los actuadores**. El ESP32 se alimenta
desde antes de S1 (o por USB), sigue vivo, **detecta la caída de 12 V por GPIO36** y pasa a Falla. Así lo
pide la especificación: el firmware detecta el interruptor, no lo reemplaza.

---

## 2. Alimentación

| Bloque | Componente sugerido | Notas |
|---|---|---|
| Fuente | 12 V DC, corriente ≥ 1.5 × la suma de las bombas, el agitador y la bomba de aire (p. ej. 12 V 5 A) **[confirmar con las bombas]** | Conmutada, con certificación |
| F1 | Fusible de acción lenta, ~1.25 × el consumo nominal de los actuadores (p. ej. 3–5 A) | Portafusible de panel |
| S1 | Interruptor de panel de 2 polos (o 1 polo en el +12 V), ≥ 10 A DC | Es el **paro general** |
| Buck 12→5 V | LM2596 o MP1584, ajustado a **5.0 V**, ≥ 2 A | Ajústalo con un multímetro **antes** de conectar nada |
| ESP32 | Por el pin **VIN/5V** desde el buck | Ver la nota sobre USB más abajo |

Consumo estimado en 5 V:

| Carga | Corriente |
|---|---|
| ESP32 con Wi-Fi AP | ~250 mA (picos de 500 mA) |
| Bobinas de relé | ~70–80 mA por relé encendido (4 relés ≈ 320 mA) |
| Módulo de pH | 5–10 mA |
| ADS1115 | < 1 mA |
| Sensor de CO₂ NDIR | 50–150 mA según el modelo **[confirmar]** |
| **Total** | **~1 A** → un buck de 2 A deja margen |

**USB y VIN a la vez:** en la mayoría de las DevKit el 5 V del USB pasa por un diodo, así que se pueden
conectar las dos fuentes. Si la placa Wromkit no tiene ese diodo **[confirmar mirando la placa]**, desconecta
VIN mientras programas por USB.

---

## 3. Mapa de pines

Los pines están definidos en [`src/config/Pins.h`](../src/config/Pins.h). Todos existen en las DevKit de
30 y de 38 pines.

| GPIO | Función | Dirección | Conexión | Notas |
|---|---|---|---|---|
| 25 | Bomba A | Salida | IN1 del módulo de relés | No es pin de arranque (strapping) |
| 26 | Bomba B | Salida | IN2 | |
| 27 | Agitador | Salida | IN3 | |
| 32 | Bomba de aire (solo barrido) | Salida | IN4 | |
| 18 | Botón Inicio | Entrada, pull-up interno | Pulsador NA a GND | Antirrebote de 50 ms en el firmware |
| 19 | Botón Pausa/Stop | Entrada, pull-up interno | Pulsador NA a GND | |
| 23 | Flotador de nivel alto | Entrada, pull-up | Flotador **NC** a GND | Abierto = nivel alto **o cable roto** → Falla |
| 21 | I2C SDA | Bidireccional | ADS1115 SDA | |
| 22 | I2C SCL | Salida | ADS1115 SCL | |
| 16 | UART2 RX | Entrada | TX del sensor de CO₂ | Solo con módulo **WROOM** (en WROVER lo usa la PSRAM) |
| 17 | UART2 TX | Salida | RX del sensor de CO₂ | Ídem |
| 36 (VP) | Detección de 12 V | Entrada analógica (ADC1) | Punto medio del divisor 100k/22k | Solo entrada; no tiene pull-up |
| 4 | OneWire DS18B20 | Bidireccional | DQ de las sondas + 4.7 kΩ a 3.3 V | Hasta 3 sondas en el mismo bus (ver 4.6) |

Pines que **no** se usan para salidas: 0, 2, 5, 12 y 15 (strapping), y 6–11 (flash). 34–39 son solo entradas.

---

## 4. Esquemas por bloque

### 4.1 Detección de los 12 V (GPIO36)

```
 +12 V (después de S1) ── R1 100 kΩ ──┬── GPIO36
                                      │
                                    R2 22 kΩ     C1 100 nF (opcional, filtro)
                                      │            │
 GND ─────────────────────────────────┴────────────┘
```

- 12 V → 2.16 V en el pin, y 14.4 V → 2.6 V: dentro del rango del ADC con atenuación de 11 dB.
- Umbrales del firmware: con ≥ 10 V hay tensión y con ≤ 9 V no la hay (histéresis).
- Si cambias las resistencias, actualiza `kRailDividerRatio = (R1 + R2) / R2` en
  [`Constants.h`](../src/config/Constants.h).
- Opcional: un zener de 3.3 V entre GPIO36 y GND como protección.

### 4.2 Flotador de nivel alto (GPIO23)

```
 3.3 V ── R 10 kΩ ──┬── GPIO23
                    │
               Flotador NC     C 100 nF (opcional)
                    │            │
 GND ───────────────┴────────────┘
```

- El flotador debe estar **cerrado con el nivel normal** y **abrirse al subir el líquido**. Muchos
  flotadores invierten su lógica según cómo se monten: verifícalo con el multímetro antes de instalarlo.
- El pull-up externo de 10 kΩ se recomienda para cables largos. El firmware también activa el pull-up
  interno (~45 kΩ).
- Un cable cortado se lee como nivel alto: falla segura.

### 4.3 Botones (GPIO18 y GPIO19)

```
 GPIO18 ── Pulsador NA "Inicio" ── GND
 GPIO19 ── Pulsador NA "Pausa/Stop" ── GND
```

- Pull-up interno; el antirrebote lo hace el firmware. Un capacitor de 100 nF en paralelo ayuda con
  cables largos.
- **El botón Pausa/Stop no es un paro de emergencia.** El paro de emergencia es S1, que corta los 12 V
  físicamente.

### 4.4 Sensor de pH → divisor → ADS1115

El módulo de pH se alimenta con 5 V y entrega **0–5 V aprox.** El ADS1115 se alimenta con **3.3 V**,
para que su bus I2C sea compatible con el ESP32, y por eso su entrada no puede superar ~3.6 V. Hace falta
un **divisor**:

```
 Módulo pH                          ADS1115 (VDD = 3.3 V, ADDR = GND → dirección 0x48)
 ┌────────┐
 │ V+  ●──┼── 5 V (buck)            VDD ── 3.3 V del ESP32
 │ G   ●──┼── GND                   GND ── GND
 │ Po  ●──┼── R3 22 kΩ ──┬── A0     SCL ── GPIO22
 │ Do  ●  │ (sin uso)    │          SDA ── GPIO21
 │ To  ●  │ (sin uso)   R4 33 kΩ    ADDR ── GND
 └────────┘              │   C 100 nF (opcional)
                        GND ─┘
```

- Relación 33 / (22 + 33) = 0.6: 5 V → 3.0 V en A0. El firmware usa ganancia ±4.096 V a 128 SPS.
- **No hace falta cambiar el código por el divisor:** la calibración con buffers mide el voltaje en A0 y
  absorbe la relación.
- Los nombres de pines `Po/Do/To` corresponden al módulo PH-4502C, el más común con esta descripción. El
  vendedor no publica el modelo: **[confirmar con la serigrafía de la placa]**. Ver
  [especificacion-componentes.md](especificacion-componentes.md#3-sensor-de-ph).
- El ADS1115 debe ir **cerca del ESP32**, y el cable de Po lo más corto posible y lejos de los cables de las
  bombas.
- **Tierra y ruido:** el módulo no está aislado. Une todas las tierras en **un solo punto** (estrella) y no
  pases la corriente de las bombas por la tierra del módulo de pH. Si la lectura salta cuando arrancan las
  bombas, conviene un aislador (módulo de pH aislado o aislador analógico/I2C).
- El pin **To** (temperatura del módulo) no se usa.

### 4.5 Sensor de CO₂ (UART2) — modelo pendiente, medición desactivada

Mientras `REACTOR_CO2=0`, el firmware no usa GPIO16/17 ni la bomba de aire (GPIO32 queda siempre apagado).

```
 Sensor NDIR             ESP32
 Vin ── 5 V (o lo que indique la hoja de datos)
 GND ── GND
 TX  ──────────────────► GPIO16 (RX2)
 RX  ◄────────────────── GPIO17 (TX2)
```

- Comprueba el **nivel lógico de la UART del sensor**. Si su TX entrega 5 V, pon un divisor (p. ej.
  10 kΩ / 20 kΩ) antes de GPIO16. El TX de 3.3 V del ESP32 casi siempre es aceptado por sensores de 5 V
  **[confirmar en la hoja de datos]**.
- Las líneas de gas, la trampa de condensado y el secante se describen en [CLAUDE.md §4](../CLAUDE.md).

### 4.6 Sondas de temperatura DS18B20 (GPIO4, OneWire)

```
 3.3 V ──┬──────────────┬──────────────┬──────────── VDD (rojo) de cada sonda
         │              │              │
       R 4.7 kΩ         │              │
         │              │              │
 GPIO4 ──┴── DQ (amarillo) sonda 1 ── DQ sonda 2 ── DQ sonda 3   (mismo bus)
 GND ─────── GND (negro) de todas las sondas
```

- Un solo bus con **hasta 3 sondas**: reactor, alimentación A y alimentación B. Con una sola sonda (la del
  reactor) se mide T; con las de alimentación, el panel también muestra **ΔT**.
- **Resistencia pull-up de 4.7 kΩ** entre DQ y 3.3 V, una sola para todo el bus. Con cables de más de ~5 m,
  baja a 2.2 kΩ.
- Alimentación normal (3 hilos, **no** modo parásito) a 3.3 V.
- Sondas **sumergibles de acero inoxidable**. El cable no debe quedar sumergido en la solución alcalina por
  tiempo prolongado.
- El rol de cada sonda se asigna por dirección desde el panel (*Calibración → Sondas de temperatura*) y se
  guarda en NVS. Sin asignación, los roles siguen el orden de detección.
- Los colores de los hilos varían según el fabricante: **[confirmar con la hoja de la sonda]**.

---

## 5. Módulo de relés

### 5.1 Qué hay que averiguar del módulo Bestep 5 V

| Dato | Cómo saberlo | Por qué importa |
|---|---|---|
| Número de canales | Contar relés / IN1…INn | Hacen falta 3 (A, B, agitador) o 4 con bomba de aire |
| **Nivel de disparo** | Jumper `H/L` (algunos modelos), serigrafía *"low level trigger"*, o la prueba de 5.3 | Define si el firmware debe invertir la salida y qué resistencia de reposo poner |
| Jumper `JD-VCC` | ¿Hay un conector de 3 pines `JD-VCC / VCC / GND`? | Permite manejar el optoacoplador con 3.3 V |
| Capacidad de contactos | Leer el relé (p. ej. SRD-05VDC-SL-C: 10 A 30 V DC) | Debe superar la corriente de arranque de la bomba |

### 5.2 Conexión recomendada según el tipo

**A. Activo en BAJO con jumper JD-VCC** (el más común, de color azul con optoacopladores):

```
 Quitar el jumper JD-VCC ↔ VCC.

 Conector de entradas:              Conector JD-VCC:
   VCC ── 3.3 V del ESP32             JD-VCC ── 5 V del buck (bobinas)
   IN1 ── GPIO25 ─┐                   GND    ── GND del buck
   IN2 ── GPIO26  │ cada IN con 10 kΩ a 3.3 V (pull-up de reposo)
   IN3 ── GPIO27  │
   IN4 ── GPIO32 ─┘
   GND ── (opcional; no se une para mantener el aislamiento óptico)
```

- Con VCC = 3.3 V: un IN en **alto (3.3 V) o sin conectar = relé apagado**; un IN en **bajo = relé
  encendido**.
- Si VCC se alimentara con 5 V, los 3.3 V del ESP32 podrían **no alcanzar para apagar** el optoacoplador:
  el relé quedaría encendido o haría ruido. Por eso se quita el jumper.
- El pull-up de 10 kΩ mantiene los relés apagados mientras el ESP32 arranca o se resetea, cuando sus pines
  están en alta impedancia.
- **El firmware actual NO sirve para este tipo:** manda nivel bajo para "apagado". Ver
  [pendientes-implementacion.md](pendientes-implementacion.md#1-driver-de-relés-bloqueante).

**B. Con jumper H/L puesto en `H`** (activo en alto):

```
   DC+ ── 5 V    DC− ── GND    IN1..IN4 ── GPIO25/26/27/32, cada uno con 10 kΩ a GND (pull-down)
```

- IN en alto = encendido; IN en bajo o sin conectar = apagado. La lógica coincide con el firmware actual,
  pero **el PWM a 20 kHz igual hay que reemplazarlo** por una salida todo/nada.
- Comprueba que 3.3 V alcanzan para activar el relé (prueba de 5.3). Si no alcanzan, usa un transistor
  (punto C).

**C. Alternativa universal:** un transistor NPN (2N2222, BC337) o un ULN2003 entre cada GPIO y el IN del
módulo. Con esto el disparo no depende de los 3.3 V.

### 5.3 Prueba de banco (sin bombas)

1. Alimenta solo el módulo de relés (5 V, y 3.3 V en VCC si es de tipo A) con los IN **sin conectar**.
   Ningún relé debe sonar y los LED deben estar apagados.
2. Une IN1 a GND. Si el relé se activa, el módulo es **activo en bajo**.
3. Une IN1 a 3.3 V. Si el relé se activa, es **activo en alto**.
4. Mide con el multímetro la continuidad **COM–NO**: se cierra con el relé activo.
5. Anota los resultados en [especificacion-componentes.md](especificacion-componentes.md#2-módulo-de-relés).

### 5.4 Contactos hacia las cargas

```
 +12 V (después de S1) ── COM  [relé n]  NO ──┬──► (+) Bomba ──┐
                                              │               │
                                    D 1N5819 / 1N4007          │
                                   (cátodo al +, ánodo al −)   │
                                              └──── (−) ───────┴── GND 12 V
```

- Usa el contacto **NO**: sin alimentación de bobina, la carga queda **apagada**.
- Pon un **diodo flyback en los bornes de cada motor** (bombas, agitador, bomba de aire). Protege los
  contactos y reduce el ruido que llega al pH.
- Opcional: un fusible por bomba y un capacitor cerámico de 100 nF en los bornes del motor (ruido de
  escobillas).
- Si la bomba de aire o el agitador son de 220 V AC, **no** los mezcles con este diagrama: requieren
  cableado de red, borneras protegidas y separación física del lado de 3.3 V.

---

## 6. Lista de materiales

| Cant. | Componente | Estado |
|---|---|---|
| 1 | ESP32 Wromkit (DevKit, ESP32-WROOM) | ✅ Elegido |
| 1 | Módulo de relés Bestep 5 V (≥ 3 canales; 4 con barrido) | ✅ Elegido · canales y disparo **[confirmar]** |
| 1 | Sensor de pH BNC + módulo analógico 0–5 V | ✅ Elegido · modelo del módulo **[confirmar]** |
| 1 | ADS1115, módulo I2C de 16 bits | 🛒 A comprar |
| 1 | Sensor de CO₂ NDIR de rango en % (UART) | ⏳ Pendiente (ver especificación) |
| 2 | Bombas de 12 V (A y B) | ⏳ Pendiente |
| 1 | Agitador de 12 V (preferible magnético) | ⏳ Pendiente |
| 0–1 | Bomba de aire de 12 V (solo arquitectura de barrido) | ⏳ Pendiente |
| 1 | Flotador de nivel normalmente cerrado | ⏳ Pendiente |
| 1–3 | Sondas DS18B20 sumergibles (reactor; alimentaciones A y B para ΔT) | ⏳ Pendiente |
| 2 | Pulsadores NA de panel (verde Inicio, rojo Pausa/Stop) | ⏳ |
| 1 | Fuente de 12 V DC (ver §2) | ⏳ |
| 1 | Buck 12→5 V, ≥ 2 A | ⏳ |
| 1 | Interruptor general de panel, ≥ 10 A DC | ⏳ |
| 1 | Portafusible + fusible de acción lenta | ⏳ |
| 3–4 | Diodos 1N5819 o 1N4007 (flyback) | ⏳ |
| — | Resistencias: 100 kΩ, 22 kΩ ×2, 33 kΩ, 10 kΩ ×5–6, 4.7 kΩ (OneWire) | ⏳ |
| — | Capacitores cerámicos de 100 nF ×4–6 | ⏳ |
| — | Borneras, cable AWG 18–20 (12 V) y AWG 24–26 (señales), caja, prensaestopas | ⏳ |
| 3 | Soluciones buffer pH 4.00 / 7.00 / 10.00 | ⏳ Para calibrar |

---

## 7. Verificación al energizar (en este orden)

1. **Sin ESP32 ni cargas:** ajusta el buck a 5.0 V. Comprueba que S1 corta el +12 V de los COM de los
   relés y del divisor.
2. **Solo el ESP32 por USB** con el firmware `sim`: el panel abre en http://192.168.4.1.
3. **Módulo de relés sin cargas** (contactos libres) con el firmware **que ya tenga el driver de relés**:
   - Al encender y al pulsar RESET de la placa, **ningún relé debe activarse**.
   - Inicio activa los relés A, B y del agitador; Pausa apaga A y B.
4. **ADS1115 + pH** con el firmware `esp32dev`: el log no debe decir `ADS1115 no responde`. En
   *Calibración → Sonda de pH*, el voltaje debe cambiar al pasar la sonda de buffer 7 a 4 o a 10.
5. **Flotador:** al levantarlo, o al desconectarlo, el panel muestra "Nivel alto".
6. **Detección de 12 V:** con S1 apagado el panel muestra "Sin 12 V" y bloquea el inicio.
7. **Con cargas:** primero agua, con las bombas sueltas en un recipiente. Calibra las bombas.
