# Problemas del diagrama eléctrico y soluciones

Revisión del diagrama *"Diagrama de Conexión Eléctrica — Sistema de Mezclado y Dosificación con ESP32
(Relés Individuales)"* (2026-12-09), actualizada con las decisiones tomadas después junto al armador del
circuito: **firmware propio adaptado a sus pines**, pH por el ADC interno, sin CO₂, sin detección de 12 V,
sin interruptor general, sin botones y sin potenciómetros.

| # | Problema | Estado | Qué hacer |
|---|---|---|---|
| 1 | Válvula ARD-317 necesita presión mínima | ⚠️ Se prueba así | Probar con agua; si no abre, llaves de paso manuales |
| 2 | pH (0–5 V) directo a GPIO34 | ✅ Resuelto con divisor 10k/10k | Verificar el capacitor **en paralelo** |
| 3 | Falta la detección de 12 V | ✅ Quitada del firmware | — |
| 4 | Sin diodos flyback en las cargas | 🔴 **Pendiente** | 1N4007 en paralelo con cada carga |
| 5 | Posible puente de +12 V a las cargas | 🔴 **Pendiente de verificar** | +12 V → COM, NO → carga |
| 6 | Pines G del módulo de pH sin tierra | 🔴 **Pendiente** | Un `G` a GND |
| 7 | Pines distintos entre el diagrama y el montaje original | ✅ El firmware conserva GPIO23/22/21/19 por defecto y ofrece `esp32dev-diagram` para GPIO25/26/27/14; confirmar el cableado antes de cargar | — |
| 8 | Faltan botones, DHT11, ADS1115 | ✅ Botones y ADS1115 descartados | Cablear el DHT11 en GPIO18 |
| 9 | Potenciómetros sin función | ✅ Quitados | — |
| 10 | Relés de 5 V con señal de 3.3 V | ⚠️ Verificar | Probar sin carga |

---

## 1. La válvula ARD-317 puede no abrir con la presión del reactor

La ficha dice *presión de funcionamiento 0.02–0.8 MPa*. Una presión **mínima** indica que es
**servoasistida**: usa la presión del propio líquido para mover el diafragma. 0.02 MPa son unos **2 m de
columna de agua**; el reactor tiene 10–15 cm (~0.001–0.0015 MPa), más de diez veces menos. Con esa presión
puede no abrir, o abrir a medias y gotear.

**Decisión:** se usa por ahora. **Probarla con agua antes de la primera corrida.** Si no abre, la salida pasa
a **llaves de paso manuales** (el relé 4 queda sin uso y el firmware no cambia). Otras opciones, si se quiere
una válvula automática: solenoide de **acción directa** ("0 bar", "zero pressure") o **válvula de bola
motorizada de 12 V** de 2 cables con retorno.

## 2. El sensor de pH va a GPIO34

El PH-4502C entrega ~2.5 V a pH 7 y **sube al bajar el pH** (~3.3 V a pH 2.4, ~3.8 V a pH 0). El montaje
usa un **divisor 10k/10k** (`Po → 10 kΩ → GPIO34 → 10 kΩ → GND`): en el pin quedan 1.25–1.9 V, dentro del
rango lineal del ADC y lejos de su máximo. **Resuelto.** El firmware multiplica por 2, promedia 32 lecturas y
aplica una mediana; precisión esperada ~±0.1–0.2 pH.

**Ojo con el capacitor de 100 nF:** debe ir **en paralelo, de GPIO34 a GND**. **En serie bloquea la señal**
(el pH es un voltaje continuo) y el pin lee ~0 V: el panel muestra "pH sin lectura". Bien conectado, con el
divisor forma un filtro que quita el ruido rápido.

## 3. Detección de los 12 V e interruptor general

**Decisión:** no hay detección de 12 V (se quitó del firmware) ni interruptor general (se apaga
desenchufando la fuente). Consecuencia: si se quema el fusible o se corta la alimentación de las cargas con el
ESP32 encendido por USB, el panel no lo detecta. Al volver a enchufar, el firmware arranca en espera con todo
apagado.

## 4. No hay diodos flyback en las cargas — pendiente

Bombas, motor del agitador y solenoide son cargas inductivas. Al abrirse el relé generan un pico de tensión
que quema los contactos y mete ruido que puede reiniciar el ESP32 o hacer saltar la lectura de pH (más
sensible ahora, con el ADC interno). El diodo del módulo de relé protege **solo su bobina**.

**Solución:** un **1N4007** (o 1N5819) en paralelo con **cada** carga, lo más cerca posible de ella:
**cátodo (raya) al +**, ánodo al −. Son 4 diodos.

## 5. Posible puente de +12 V directo a las cargas — verificar

En el dibujo, la línea roja vertical del lado derecho parece llevar +12 V directo a la entrada de cada carga,
además de pasar por el relé. Si está unida así, **las cargas quedan siempre encendidas**.

**Solución:** cada carga recibe el + **solo a través de su relé**:

```
 +12 V ── COM [relé]  NO ── carga (+)          carga (−) ── GND
                      NC ── sin conexión
```

Verificar con el multímetro, sin tensión: con el relé en reposo no debe haber continuidad entre +12 V y el +
de ninguna carga.

## 6. Pines G del módulo de pH sin tierra — pendiente

Los dos pines `G` del módulo no tienen conexión en el dibujo. Sin la tierra del módulo, `Po` no tiene
referencia y la lectura flota. **Solución:** al menos un `G` a GND, en el mismo punto de tierra que el ESP32.

## 7. Pines

**Resuelto:** el firmware usa los pines del montaje ([`Pins.h`](../src/config/Pins.h)):

| GPIO | Conexión |
|---|---|
| 23 | IN relé 1 — bomba A |
| 22 | IN relé 2 — bomba B |
| 21 | IN relé 3 — agitador |
| 19 | IN relé 4 — válvula de salida |
| 34 | pH (divisor 10k/10k) |
| 18 | DATA del DHT11 |

## 8. Componentes que no estaban

- **Botones físicos:** descartados; el control es solo por el panel web.
- **ADS1115:** no hace falta (pH por el ADC interno).
- **DHT11:** va en **GPIO18**, alimentado a **3.3 V** (no a 5 V: su pull-up va a VCC y el GPIO no tolera 5 V).
  Agregarlo al diagrama.

## 9. Potenciómetros

**Resuelto:** se quitaron. Las bombas son de velocidad fija y su caudal se mide a mano desde el panel
(*Calibración → Bombas*). Si A y B dan caudales distintos, el panel muestra la relación estequiométrica para
corregir con las concentraciones.

## 10. Relés de 5 V manejados con 3.3 V — verificar

Los módulos de relé de 5 V con optoacoplador suelen activarse en **bajo**. Con la entrada en alto (3.3 V) y
el módulo a 5 V, al LED del optoacoplador le quedan ~0.5 V: casi siempre se apaga, pero en algunos módulos
el relé queda pegado o no suelta del todo.

**Solución:** antes de conectar cargas, probar cada relé con el ESP32: al encender y al pulsar RESET
**ningún relé debe activarse**, y cada salida debe activar y soltar su relé. Si alguno no suelta: módulo con
jumper JD-VCC (entradas a 3.3 V, bobina a 5 V) o un transistor por canal. Si son activos en alto, poner
`kRelayActiveLow = false` en `Pins.h`.

---

## Lo que está bien

- Fuente de 12 V con fusible F1, capacitores C1/C2 y TVS SMBJ12A (correcta mientras la fuente no pase de
  ~13 V).
- LM2596 a 5 V con C3/C4 alimentando VIN del ESP32, los relés y el módulo de pH.
- Tierra común para todo.
- Los relés no usan pines de arranque (strapping).
- El divisor del pH hacia GPIO34 (ADC1, que funciona con Wi-Fi).

## Orden sugerido

1. Corregir el cableado: diodos (4), puente de +12 V (5), tierra del pH (6), capacitor en paralelo (2).
2. Probar los relés sin carga (10) y seguir la verificación de
   [interfaz-electronica.md §7](interfaz-electronica.md#7-verificación-al-energizar-en-este-orden).
3. Probar la válvula con agua (1).
