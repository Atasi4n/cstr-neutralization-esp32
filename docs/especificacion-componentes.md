# Especificación de componentes

Qué falta saber de cada componente para cerrar el diseño, cómo averiguarlo y con qué criterio elegir lo que
aún no se compró. Cada sección termina con una **ficha** para completar. Al completarla, actualiza también
[CLAUDE.md](../CLAUDE.md) (§1, "Componentes ya elegidos").

Resumen:

| # | Componente | Estado | ¿Afecta al código? |
|---|---|---|---|
| 1 | ESP32 Wromkit | Elegido | No, salvo si fuera WROVER (pines 16/17) |
| 2 | Módulo de relés Bestep 5 V | Elegido, faltan datos | **Sí**: driver todo/nada y nivel de disparo |
| 3 | Sensor de pH analógico BNC | Elegido, faltan datos | No con ADS1115 + divisor; **sí** si se usa el ADC interno |
| 4 | ADS1115 | A comprar | No (ya soportado) |
| 5 | Sensor de CO₂ | Pendiente; medición desactivada (`REACTOR_CO2=0`) | **Sí**: driver UART del modelo |
| 6 | Medición de flujo de gas / bomba de aire | Pendiente | **Sí**: elegir la arquitectura de CO₂ |
| 7 | Bombas A y B | Pendiente | No (se calibran), pero fijan el caudal |
| 8 | Agitador | Pendiente | No |
| 9 | Flotador | Pendiente | No, si es NC |
| 10 | Alimentación (fuente, buck, fusible, interruptor) | Pendiente | Solo el divisor de 12 V |
| 11 | Botones | Pendiente | No |
| 12 | Sondas de temperatura DS18B20 | Activada, modelo pendiente | No (ya soportado, `REACTOR_TEMPERATURE=1`) |

---

## 1. ESP32 Wromkit

Es una DevKit genérica. Lo que importa:

- **Módulo:** debe decir **ESP32-WROOM-32** en la tapa metálica. Si dice **WROVER**, los GPIO16/17 están
  ocupados por la PSRAM y hay que mover la UART del CO₂ (p. ej. a 13/14) en `Pins.h`.
- **Pines:** las de 30 y de 38 pines exponen todos los GPIO usados.
- **Chip USB:** CP2102 o CH340, para saber qué driver instalar.
- **VIN:** si tiene diodo entre el USB y VIN (ver [interfaz-electronica.md §2](interfaz-electronica.md#2-alimentación)).

| Ficha | Valor |
|---|---|
| Módulo (WROOM / WROVER) | |
| Pines (30 / 38) | |
| Chip USB | |
| Diodo USB–VIN (sí / no) | |

## 2. Módulo de relés

Con relés, **los actuadores pasan a ser todo/nada**. Consecuencias:

- **No hay control de caudal:** cada bomba da su caudal nominal a 12 V. El caudal de la receta lo fija la
  bomba elegida (ver §7).
- **El agitador va a velocidad fija.** Si es magnético con perilla, la velocidad se ajusta a mano.
- **Vida útil:** un relé mecánico aguanta ~100 000 maniobras. Conmutar solo al iniciar o parar está bien.
  Hacer "PWM lento" con el relé para bajar el caudal lo desgasta (ver
  [pendientes-implementacion.md](pendientes-implementacion.md#1-driver-de-relés-bloqueante)).

Datos a averiguar (procedimiento en [interfaz-electronica.md §5.3](interfaz-electronica.md#53-prueba-de-banco-sin-bombas)):

| Ficha | Valor |
|---|---|
| Número de canales | |
| Modelo del relé (serigrafía) y contactos (A / V) | |
| Nivel de disparo (bajo / alto / jumper H-L) | |
| ¿Tiene jumper JD-VCC? | |
| ¿Se activa con 3.3 V en IN? (si es activo en alto) | |
| Asignación de canales | 1 = Bomba A, 2 = Bomba B, 3 = Agitador, 4 = Aire |

## 3. Sensor de pH

**Lo que se sabe** (página del vendedor, SKU SB26): alimentación de 5 V DC, consumo de 5–10 mA, salida
analógica de 0–5 V aprox., rango de 0–14 pH, precisión típica de ±0.1 pH (depende de la calibración),
conector BNC, sonda "para líquidos (hidropónico)" de ~10 cm con ~1 m de cable, y operación entre 0 y 50 °C.
**No se publican** el chip del módulo, el pinout ni la pendiente en V/pH.

**Probablemente** es un **PH-4502C**: pines `V+ G G Po Do To`, dos potenciómetros, ~2.5 V a pH 7, y el
voltaje sube cuando el pH baja.

**Cómo confirmarlo:**

1. Mira la serigrafía de la placa y anota los nombres de los pines.
2. Alimenta con 5 V y mide `Po` con la sonda en buffer 7, luego en 4 y en 10. Anota los tres voltajes.
3. Cortocircuita el BNC (centro con malla): debería dar ~2.5 V. Si no, el potenciómetro de offset ajusta el
   cero. Esto es opcional, porque la calibración del firmware corrige cualquier offset.
4. Comprueba que el voltaje máximo de `Po` (buffer 4 o menor) no supere ~5 V, para dimensionar el divisor.

**Decisión: cómo leerlo**

| Opción | Hardware | Código | Recomendación |
|---|---|---|---|
| **ADS1115 + divisor 22k/33k** | Comprar el ADS1115 | Ya implementado | ✅ Recomendada (16 bits, sin ruido de Wi-Fi) |
| ADC interno (GPIO34/35/39, ADC1) + divisor | Nada extra | Hay que escribir una clase nueva | Solo de emergencia: ruidoso, no lineal; CLAUDE.md lo prohíbe para el pH |

**Limitaciones del sensor a tener en cuenta:**

- Una sonda "hidropónica" de gel no está pensada para burbujeo continuo de CO₂. Inclínala 15–45° y
  aléjala de las burbujas (ver [CLAUDE.md §4](../CLAUDE.md)).
- El módulo **no está aislado**: si hay saltos de lectura con las bombas encendidas, hace falta un aislador.
- Guarda la sonda en solución de almacenamiento (KCl 3 M) o en buffer 4, nunca seca ni en agua destilada.

| Ficha | Valor |
|---|---|
| Chip y pines del módulo | |
| V en buffer 4 / 7 / 10 | |
| V máximo observado | |
| Método de lectura (ADS1115 / interno) | |
| Divisor (R3 / R4) | 22 k / 33 k |

## 4. ADS1115

Módulo I2C de 16 bits, con 4 canales. Se usa solo A0. Cualquier módulo genérico sirve.

- Alimentación: **3.3 V** (ver el divisor en [interfaz-electronica.md §4.4](interfaz-electronica.md#44-sensor-de-ph--divisor--ads1115)).
- ADDR a GND, lo que da la dirección 0x48 (`Ads1115Adc` usa 0x48 por defecto).

## 5. Sensor de CO₂

**Requisito:** medir **porcentaje en volumen** (el gas del reactor es casi 100 % CO₂). Los sensores de ppm
como el **MH-Z19 o el SCD30 no sirven**, porque se saturan.

| Criterio | Arquitectura A (barrido con aire) | Arquitectura B (flujo directo) |
|---|---|---|
| Rango necesario | 0–5 / 10 / 20 % según el flujo de aire | 0–100 % (pureza), opcional |
| Ejemplos | Winsen **MH-Z16** (0–5/10/15 %), GSS **SprintIR-W** 0–20 % | SprintIR-W 0–100 % + sensor de flujo de gas |
| Interfaz | UART (ya está reservada en GPIO16/17) | UART + sensor de flujo |

Al elegir, confirma:

- **Tensión de alimentación y consumo** (impacta el buck).
- **Nivel lógico de la UART** (3.3 V o 5 V).
- **Protocolo:** comando de lectura, baudios, checksum. Es lo que necesita el driver.
- **Calentamiento** (warm-up): durante ese tiempo el firmware bloquea el inicio, porque no hay lectura válida.
- **Plazo de entrega:** algunos tardan semanas.
- Si es de **flujo pasante** (SprintIR-W) o de **difusión** (MH-Z16 dentro de una cámara).

Con la arquitectura A, haz este cálculo para elegir el rango. Si el flujo de aire es mucho mayor que el de
CO₂, entonces x ≈ Q_CO₂ / Q_aire. Por ejemplo, con 0.9 L/min de CO₂ y 10 L/min de aire, x ≈ 8 %: hace
falta un sensor de 0–10 % o 0–20 %.

| Ficha | Valor |
|---|---|
| Arquitectura (A / B) | |
| Modelo y rango | |
| Alimentación / consumo | |
| UART: baudios, nivel lógico, protocolo | |
| Calentamiento (s) | |

## 6. Flujo de gas o bomba de aire

- **Arquitectura A:** bomba de aire de 12 V con **flujo conocido y estable** (L/min). Con relé no se puede
  regular, así que el flujo se mide una vez (rotámetro o probeta invertida) y se carga en la receta como
  "flujo de aire de barrido". Contra: arrastra CO₂ disuelto y **sube el pH**.
- **Arquitectura B:** sensor de flujo de gas de bajo caudal (0–1 o 0–5 L/min) con salida digital (I2C o
  UART) o analógica. Hace falta un driver nuevo `GasFlowSensor`.

| Ficha | Valor |
|---|---|
| Bomba de aire: modelo, flujo medido (L/min), corriente | |
| Sensor de flujo: modelo, rango, interfaz | |

## 7. Bombas A y B

Con relés, **el caudal de la bomba es el caudal de la receta**. Elige el modelo por el caudal objetivo:

| Q por bomba | τ (2.5 L) | Comentario |
|---|---|---|
| 0.1–0.25 L/min | 12.5–5 min | Recomendado: bajo consumo de reactivos, CO₂ manejable |
| 1–2 L/min | 1.25–0.6 min | Rango original; mucho CO₂ (hasta 7.4 L/min) y mucho reactivo |

- **Peristálticas** (recomendadas): caudal estable y casi insensible a la contrapresión. Las dos bombas
  deben ser **del mismo modelo y con la misma manguera**.
- **Diafragma:** más caudal, menos precisas, y cada una con su caudal propio.
- **Si A y B no dan el mismo caudal**, la neutralización deja de ser exacta. Se puede compensar a mano con la
  concentración de bicarbonato: [NaHCO₃] = 3 · [cítrico] · Q_A / Q_B. Hoy la vista previa de la receta
  supone caudales iguales. La otra salida es la mejora opcional de [pendientes-implementacion.md](pendientes-implementacion.md#1-driver-de-relés-bloqueante).
- Mide la **corriente de arranque** para dimensionar el fusible y verificar los contactos del relé.

| Ficha | Bomba A | Bomba B |
|---|---|---|
| Tipo y modelo | | |
| Tensión / corriente nominal / de arranque | | |
| Caudal medido a 12 V (L/min) | | |

## 8. Agitador

Se recomienda **agitador magnético** por el sellado de la tapa (CLAUDE.md, decisión pendiente 4). Con relé:
velocidad fija o ajustada a mano. Si es de 220 V AC, ver la advertencia de
[interfaz-electronica.md §5.4](interfaz-electronica.md#54-contactos-hacia-las-cargas).

| Ficha | Valor |
|---|---|
| Tipo (magnético / hélice) y tensión | |
| Corriente | |

## 9. Flotador de nivel alto

Cualquier flotador de contacto seco (reed) sirve, siempre que quede **cerrado con nivel normal y abierto con
nivel alto**. Debe ser de material compatible con soluciones ácidas o alcalinas diluidas (PP o PVDF; evita
el latón).

| Ficha | Valor |
|---|---|
| Modelo / material | |
| Lógica verificada (NC con nivel normal) | |

## 10. Alimentación

| Ficha | Valor |
|---|---|
| Fuente de 12 V: modelo y corriente | |
| Buck: modelo y tensión ajustada | |
| Fusible F1 (A, tipo) | |
| Interruptor general | |
| Divisor de detección de 12 V (R1 / R2) | 100 k / 22 k |

## 11. Botones

Dos pulsadores NA de panel (16–22 mm). Si tienen LED, sus 12 V **no** deben entrar al ESP32.

## 12. Sondas de temperatura (DS18B20)

Sonda **DS18B20 sumergible**, con vaina de acero inoxidable y cable de 3 hilos (VDD, DQ, GND). Cualquier marca
sirve: el firmware las detecta en el bus OneWire y el rol se asigna desde el panel. Conexión en
[interfaz-electronica.md §4.6](interfaz-electronica.md#46-sondas-de-temperatura-ds18b20-gpio4-onewire).

- **1 sonda** (reactor): temperatura actual y compensación del pH.
- **3 sondas** (reactor, alimentación A y B): además **ΔT**. El efecto térmico esperado es de solo
  −0.1 a −0.3 °C, del orden de la exactitud del DS18B20 (±0.5 °C): para verlo conviene comparar las sondas
  entre sí en el mismo baño antes del ensayo.
- Verifica que el cable y el sello resistan soluciones ácidas y alcalinas diluidas.

| Ficha | Valor |
|---|---|
| Modelo y cantidad | |
| Colores de hilos (VDD / DQ / GND) | |
| Dirección y rol de cada sonda | |
| Diferencia entre sondas en el mismo baño (°C) | |
