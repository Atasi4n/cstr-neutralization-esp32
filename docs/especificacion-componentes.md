# Especificación de componentes

Componentes del **montaje real** (2026-12-09), qué falta saber de cada uno y cómo averiguarlo. Cada sección
termina con una **ficha** para completar. Al completarla, actualiza también [CLAUDE.md](../CLAUDE.md) (§1.1).

Resumen:

| # | Componente | Estado | ¿Afecta al código? |
|---|---|---|---|
| 1 | ESP32 DevKit V1 (30 pines) | Montado | No |
| 2 | 4 módulos de relé individuales de 5 V | Montados, falta confirmar el disparo | Solo `kRelayActiveLow` |
| 3 | Sensor de pH: kit Hilitand PH0-14 (módulo PH-4502C), por el ADC interno | Montado | No (ya soportado) |
| 7 | Bombas A y B (velocidad fija) | Montadas | No: se mide su caudal desde el panel |
| 8 | Agitador | Montado | No |
| 9 | Válvula de salida ARD-317 + llave de paso manual | Montada, **probar con agua** | No |
| 10 | Alimentación (fuente, LM2596, fusible) | Montada | No |
| 12 | Temperatura: DHT11 | Montado | No (driver `Dht11Sensor` listo) |
| — | ADS1115, sensor de CO₂, bomba de aire, botones, flotador, interruptor general | **No se usan** | — |

---

## 1. ESP32 DevKit V1

DevKit genérica de 30 pines con módulo ESP32-WROOM-32. Lo que importa:

- **Chip USB:** CP2102 o CH340, para saber qué driver instalar.
- **VIN:** si tiene diodo entre el USB y VIN (ver [interfaz-electronica.md §2](interfaz-electronica.md#2-alimentación)).

| Ficha | Valor |
|---|---|
| Módulo | ESP32-WROOM-32 |
| Pines | 30 |
| Chip USB | |
| Diodo USB–VIN (sí / no) | |

## 2. Módulos de relé

Cuatro módulos individuales de 5 V. Con relés, **los actuadores son todo/nada**:

- **No hay control de caudal:** cada bomba da su caudal a 12 V, que se mide desde el panel (§7).
- **El agitador va a velocidad fija.**
- **Vida útil:** un relé mecánico aguanta ~100 000 maniobras; conmutar solo al iniciar o parar está bien.

Datos a averiguar (procedimiento en [interfaz-electronica.md §5](interfaz-electronica.md#5-módulos-de-relé)):

| Ficha | Valor |
|---|---|
| Modelo del relé (serigrafía) y contactos (A / V) | |
| Nivel de disparo (bajo / alto / jumper H-L) | Se asume bajo (`kRelayActiveLow = true`) |
| ¿Sueltan con 3.3 V en IN? | |
| Asignación | Relé 1 = bomba A (GPIO23), 2 = bomba B (22), 3 = agitador (21), 4 = válvula (19) |

## 3. Sensor de pH

**Modelo comprado** (2026-12-09): **Hilitand "PH Module Probe Kit, PH0-14 Value Detect Sensor Module + PH
Electrode Probe BNC"**. Reemplaza al MTLAB SB26 que se había considerado. Ficha del vendedor: alimentación
5 ± 0.2 V, 5–10 mA (0.5 W), rango pH 0–14, respuesta 5 s, estabilización 60 s, detección de temperatura
0–80 °C, operación −10 a 50 °C, salida de voltaje analógica.

Es un módulo **PH-4502C**: pines `To Do Po G G V+`, dos potenciómetros (offset y límite de `Do`), ~2.5 V a
pH 7 y el voltaje **sube cuando el pH baja** (~0.17–0.18 V/pH): ~3.3 V a pH 2.4 (exceso de cítrico) y
~3.8 V a pH 0. **Por eso no puede ir directo a un GPIO del ESP32** (máx. ~3.6 V, y el ADC interno ya no es
lineal por encima de ~2.5 V): en el montaje va a **GPIO34 por un divisor 10k/10k** (1.25–1.9 V en el pin) con
100 nF de GPIO34 a GND. `To` mide la temperatura de la placa del módulo, no la del líquido, y no se usa.

**Cómo confirmarlo:**

1. Mira la serigrafía de la placa y anota los nombres de los pines.
2. Alimenta con 5 V y mide `Po` con la sonda en buffer 7, luego en 4 y en 10. Anota los tres voltajes.
3. Cortocircuita el BNC (centro con malla): debería dar ~2.5 V. Si no, el potenciómetro de offset ajusta el
   cero. Esto es opcional, porque la calibración del firmware corrige cualquier offset.
4. Comprueba que el voltaje máximo de `Po` (buffer 4 o menor) no supere ~4.9 V (con el divisor 10k/10k el
   pin no debe pasar de ~2.45 V para seguir en el rango lineal del ADC).

**Decisión: cómo leerlo** — se usa el **ADC interno** (decisión del montaje real):

| Opción | Hardware | Código | Estado |
|---|---|---|---|
| **ADC interno GPIO34 (ADC1) + divisor 10k/10k** | Nada extra | `AnalogIn` + `PhSensor` | ✅ **En uso**. ~±0.1–0.2 pH |
| ADS1115 + divisor 22k/33k | Comprar el ADS1115 | Borrado (recuperable de git) | Mejora futura si el ruido es mucho |

**Limitaciones del sensor a tener en cuenta:**

- Una sonda "hidropónica" de gel no está pensada para burbujeo continuo de CO₂. Inclínala 15–45° y
  aléjala de las burbujas (ver [CLAUDE.md §4](../CLAUDE.md)).
- El módulo **no está aislado**: si hay saltos de lectura con las bombas encendidas, revisar los diodos
  flyback y las tierras antes de pensar en un aislador.
- Guarda la sonda en solución de almacenamiento (KCl 3 M) o en buffer 4, nunca seca ni en agua destilada.

| Ficha | Valor |
|---|---|
| Chip y pines del módulo | PH-4502C · `To Do Po G G V+` (confirmar con la serigrafía) |
| V en buffer 4 / 7 / 10 | |
| V máximo observado | |
| Método de lectura | ADC interno, GPIO34 |
| Divisor | 10 k / 10 k (`kPhDividerFactor = 2`) |

## 4–6. ADS1115, sensor de CO₂ y bomba de aire

**No se usan en este montaje.** La medición de CO₂ se descartó (2026-12-09) y su código (estimadores de
barrido y de flujo directo, bomba de aire) se borró; queda en el historial de git. Si vuelve, recordar: el
sensor debe ser **de rango en %** (MH-Z16, SprintIR-W); los de ppm (MH-Z19, SCD30) se saturan.

## 7. Bombas A y B

Velocidad fija por relé: **el caudal de cada bomba es el que se usa en la corrida**. Se mide desde el panel
(encendida N s → mL recogidos) y queda en NVS.

| Q total (A + B) | τ (2.5 L) | Comentario |
|---|---|---|
| 0.2–0.5 L/min | 12.5–5 min | Bajo consumo de reactivos |
| 2–4 L/min | 1.25–0.6 min | Mucho reactivo y mucho CO₂ |

- **Si A y B no dan el mismo caudal**, la neutralización deja de ser exacta. El panel muestra la relación
  estequiométrica; se compensa con la concentración de bicarbonato: [NaHCO₃] = 3 · [cítrico] · Q_A / Q_B.
- Mide la **corriente de arranque** para verificar el fusible y los contactos del relé.

| Ficha | Bomba A | Bomba B |
|---|---|---|
| Tipo y modelo | | |
| Tensión / corriente nominal / de arranque | | |
| Caudal medido (L/min) | | |

## 8. Agitador

Motor de 12 V por relé, velocidad fija. Diodo flyback en sus bornes.

| Ficha | Valor |
|---|---|
| Tipo (magnético / hélice) y tensión | |
| Corriente | |

## 9. Salida de líquido: válvula solenoide + llave de paso

No hay rebose ni flotador. La salida es una **válvula solenoide** que el firmware abre **solo en marcha**
(`Running`) y cierra en pausa, fin, falla, espera y calibración, en serie con una **llave de paso manual**
que fija el caudal de salida.

- **Normalmente cerrada (NC)** y de **12 V DC**: sin energía (fuente desenchufada, relé suelto, ESP32
  reiniciando) queda cerrada y el reactor no se vacía.
- Para líquido por **gravedad**: muchas solenoides baratas son "servoasistidas" y necesitan ~0.2–0.5 bar de
  diferencia de presión para abrir; con la columna de unos centímetros del reactor **no abren**. Buscar
  **acción directa** ("direct acting", "0 bar" o "zero pressure").
- Cuerpo de plástico o inoxidable y sello EPDM/FKM (no latón): soluciones ácidas y alcalinas diluidas.
- Diodo flyback en la bobina (1N4007), igual que los motores.

**Cómo queda el nivel:** con salida por gravedad el sistema se autorregula (si el nivel sube, aumenta la
columna y sale más). El volumen de equilibrio depende de cuánto se abra la llave: ajustarla en una corrida de
prueba con agua para que el nivel se estabilice en ~2.5 L. Si el volumen real difiere, el τ que calcula el
panel (V/Q) no coincide. **Sin flotador, nada detiene un desborde** si la llave queda casi cerrada o la
salida se tapa: vigilar el nivel en las primeras corridas. La salida debe quedar por debajo del líquido
(con trampa en U) para que el CO₂ no escape por ahí.

| Ficha | Valor |
|---|---|
| Válvula: modelo, tensión, corriente | **ARD-317** (NC, 12 V, 300 mA, 1/2"), se usa **por ahora** |
| ¿Abre con la columna del reactor? (probar con agua) | Dudoso: pide ≥ 0.02 MPa. Si no abre → llaves de paso manuales |
| Material del cuerpo / sello | |
| Llave de paso: tipo (aguja / bola) y material | |

## 10. Alimentación

Sin interruptor general (se apaga desenchufando) y sin detección de 12 V.

| Ficha | Valor |
|---|---|
| Fuente de 12 V: modelo y corriente | ≥ 8 A |
| Buck: modelo y tensión ajustada | LM2596, 5.0 V |
| Fusible F1 (A, tipo) | 10 A |

## 12. Temperatura: DHT11

- Un solo sensor (rol "reactor"); resolución 1 °C y exactitud **±2 °C**. Lectura cada 2 s.
- **No es sumergible**: mide **aire**. Montarlo fuera del espacio de cabeza (el gas del reactor está saturado
  de humedad y con CO₂; el DHT11 se condensa y se arruina). En la práctica mide la temperatura ambiente,
  que se usa como aproximación de la del líquido para compensar el pH (error de pendiente ~0.3 % por °C).
- Con su exactitud **no sirve para ver el ΔT de la reacción** (~0.1–0.3 °C).
- Alimentar el módulo a **3.3 V**: su resistencia de pull-up va a VCC y el GPIO no tolera 5 V. Si solo viene
  el sensor suelto (4 patas), poner 10 kΩ de DATA a 3.3 V.

| Ficha | Valor |
|---|---|
| Formato (módulo de 3 pines / sensor suelto) | |
| Ubicación | |
| Pin | GPIO18 |
