# Especificación de componentes

Características de los componentes del montaje. El conexionado está en
[interfaz-electronica.md](interfaz-electronica.md).

| Componente | Modelo |
|---|---|
| Microcontrolador | ESP32 DevKit V1 (30 pines, ESP32-WROOM-32) |
| Relés | 4 módulos individuales de 5 V, activos en bajo |
| Sensor de pH | Kit Hilitand PH0-14 (módulo PH-4502C + electrodo BNC) |
| Temperatura | DHT11 |
| Bombas A y B | 12 V, velocidad fija |
| Agitador | Motor de 12 V |
| Salida de líquido | Válvula solenoide ARD-317 + llave de paso manual |
| Alimentación | Fuente de 12 V ≥ 8 A, fusible de 10 A, LM2596 a 5 V |

---

## 1. Relés

Con relés, **los actuadores son todo/nada**: cada bomba entrega su caudal a 12 V y el agitador gira a
velocidad fija.

| Relé | Carga | GPIO |
|---|---|---|
| 1 | Bomba A | 23 |
| 2 | Bomba B | 22 |
| 3 | Agitador | 21 |
| 4 | Válvula de salida | 19 |

## 2. Sensor de pH

Módulo **PH-4502C** con pines `To Do Po G G V+`, alimentado a 5 V.

- Entrega ~2.5 V a pH 7 y el voltaje **sube cuando el pH baja** (~0.18 V/pH): ~3.3 V a pH 2.4.
- Se lee por el **ADC interno en GPIO34** con un divisor 10k/10k (`kPhDividerFactor = 2`) y 100 nF a GND.
- Precisión ~±0.1–0.2 pH.
- `To` mide la temperatura de la placa del módulo y no se usa.
- La sonda se inclina 15–45° y se aleja de las burbujas de CO₂.
- Se guarda en solución de almacenamiento (KCl 3 M) o en buffer 4, nunca seca ni en agua destilada.

## 3. Bombas A y B

Velocidad fija por relé. El caudal de cada una se mide desde el panel (encendida N s → mL recogidos) y queda
guardado en el ESP32.

| Q total (A + B) | τ (2.5 L) | Comentario |
|---|---|---|
| 0.2–0.5 L/min | 12.5–5 min | Bajo consumo de reactivos |
| 2–4 L/min | 1.25–0.6 min | Mucho reactivo y mucho CO₂ |

Si A y B no dan el mismo caudal, se compensa con la concentración de bicarbonato:
[NaHCO₃] = 3 · [cítrico] · Q_A / Q_B.

## 4. Agitador

Motor de 12 V por relé, velocidad fija, con diodo flyback en sus bornes.

## 5. Salida de líquido

Una **válvula solenoide ARD-317** (normalmente cerrada, 12 V, 300 mA, 1/2") que el firmware abre **solo en
marcha**, en serie con una **llave de paso manual** que fija el caudal de salida.

- Sin energía queda cerrada y el reactor no se vacía.
- Con salida por gravedad el nivel se autorregula. La llave se ajusta para que se estabilice en ~2.5 L.
- No hay flotador: vigilar el nivel durante la corrida.
- La salida queda por debajo del líquido para que el CO₂ no escape por ahí.

## 6. Alimentación

Fuente de 12 V ≥ 8 A con fusible de 10 A; un LM2596 ajustado a 5.0 V alimenta el ESP32, los relés y el módulo
de pH. No hay interruptor general: se apaga desenchufando la fuente.

## 7. Temperatura: DHT11

- Un solo sensor, conectado a GPIO18 y alimentado a **3.3 V**.
- Resolución 1 °C, exactitud ±2 °C, una lectura cada 2 s.
- **No es sumergible**: mide el aire, que se usa como aproximación de la temperatura del líquido para
  compensar el pH.
