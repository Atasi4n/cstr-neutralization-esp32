# Operación y calibración

Uso del panel, calibraciones y procedimiento de una corrida en el **montaje real** (bombas de velocidad fija
por relé, pH por el ADC interno, DHT11). Para conectarte al panel, ver
[instalacion.md §4](instalacion.md#4-abrir-el-panel).

El panel web es el **único control**: no hay botones físicos ni interruptor general (se apaga desenchufando).

---

## 1. El panel

| Sección | Qué muestra o hace |
|---|---|
| Encabezado | Estado (En espera, En marcha, En pausa, Detenido, FALLA, Calibrando bomba), conexión, insignia SIMULACIÓN |
| Avisos | Banda roja: fallas activas, o motivo de inicio bloqueado. Banda amarilla: bombas o pH sin calibrar, caudales A/B distintos |
| Control | Inicio, Pausa/Stop, Reset; tiempo bombeado y restante |
| Métricas | pH con el color esperado de la col morada, temperatura (DHT11), caudales A/B, válvula de salida, agitador |
| Gráfico | pH en función del tiempo de la corrida actual; casilla **Zoom pH 4–8** (eje fijo en 4–8 que se amplía solo si el pH sale de ese rango; se recuerda en cada navegador); enlace al CSV |
| Receta | Duración y concentraciones, vista previa (caudales medidos, τ, consumos, estequiometría), Aplicar / Descartar |
| Corridas guardadas | Últimas 10 corridas en CSV para descargar |
| Calibración | Caudal de las bombas y sonda de pH (solo en espera) |
| Simulación | Solo en `sim`: sonda de pH muerta, sonda en un buffer |

## 2. Estados

```
 En espera ──Inicio──► En marcha ──Pausa──► En pausa ──Stop──► Detenido ──Reset──► En espera
                          ▲                     │
                          └──────Inicio─────────┘
 En marcha / En pausa / Detenido ──falla──► FALLA ──Reset (falla resuelta)──► En espera
 En espera ──Encender bomba──► Calibrando bomba ──(tiempo cumplido o Abortar)──► En espera
```

| Estado | Bombas | Válvula de salida | Agitador | Registro |
|---|---|---|---|---|
| En espera | apagadas | cerrada | apagado | no |
| En marcha | encendidas | **abierta** | encendido | sí |
| En pausa | apagadas | cerrada | encendido | sí (cronómetro congelado) |
| Detenido | apagadas | cerrada | encendido ~2 min | ~2 min más |
| FALLA | apagadas | cerrada | apagado | ~2 min más |
| Calibrando bomba | solo la elegida | cerrada | apagado | no |

- **La duración cuenta solo el tiempo de bombeo.**
- **Reset** solo después de **vaciar el botellón y rellenar el reactor con 2.5 L de agua destilada**: pone a
  cero el efluente acumulado.
- En **En espera**, una falla **no** lleva a FALLA: solo bloquea el inicio.

### 2.1 Prueba de componentes (relés a mano)

Para revisar el cableado y la alimentación de cada carga: enlace **Prueba de componentes** arriba del panel
(página `componentes.html`). Desde ahí se enciende y apaga cada relé por separado, varios seleccionados a la
vez o todos juntos, y se ve el estado de cada uno.

- Solo funciona **en espera**. Mientras haya algo encendido, el estado es **Prueba de componentes** y no se
  puede iniciar una corrida.
- Cada relé es independiente: la válvula **no** se abre sola con las bombas.
- Todo se apaga al apagar el último relé, con **Apagar todos**, con **Apagar todo** (Pausa) en el panel, o
  **solo tras 10 min** sin tocar ningún relé.
- No hay protecciones de pH ni de nivel: probar primero sin líquido o con agua.
- Diagnóstico de la fuente: si con un relé suena el clack y con **Encender todos** no, la alimentación de 5 V
  de las bobinas (JD-VCC) es débil.

También desde la consola serie: `rele a|b|ag|va|todos 1|0`.

### 2.2 Modo prueba (sin pH)

Para probar bombas, válvula y agitador **antes de calibrar el pH** (o con la sonda desconectada): en
*Control*, marcar **Modo prueba** (pide confirmación). Con el modo prueba:

- el inicio no exige pH calibrado y las fallas de pH no detienen la corrida;
- la banda amarilla muestra **MODO PRUEBA** todo el tiempo;
- **botellón lleno** sigue deteniendo todo;
- el CSV se graba igual (pH vacío) y en la columna `faults` aparecen las fallas de pH ignoradas.

Solo se activa o desactiva **en espera** y se apaga solo al reiniciar el ESP32. No usarlo en una corrida real
con reactivos: si la sonda falla, el reactor sigue.

## 3. Fallas

| Falla (panel) | Causa | Qué hacer |
|---|---|---|
| pH sin calibrar | La sonda no tiene calibración guardada (el voltaje sí se ve en *Calibración*) | Calibrar con buffers (§6), o usar el **modo prueba** (§2.1) |
| pH sin lectura | pH calibrado pero más de 10 s sin pH válido: sonda o módulo desconectados, capacitor de GPIO34 en serie o pH fuera de 0–14 | Revisar el cableado (ver [interfaz-electronica.md §4.1](interfaz-electronica.md#41-sensor-de-ph-ph-4502c--gpio34)) y recalibrar |
| botellon lleno | El efluente llegó al 90 % de la capacidad configurada | Vaciar el botellón; Reset |

Ante una falla **se apagan todos los actuadores** y la falla queda registrada hasta el Reset.

**Lo que el firmware NO detecta** (no hay sensores): desborde del reactor, falta de 12 V en las cargas, válvula
que no abre, bomba que no bombea. Vigilar el reactor durante las corridas.

## 4. Receta

| Campo | Significado |
|---|---|
| Duración de bombeo (min) | Tiempo total con las bombas encendidas |
| Ácido cítrico en A (M) | Concentración de la alimentación A |
| NaHCO₃ en B (M) | Para neutralizar exactamente con caudales iguales: 3 × la del cítrico |
| Capacidad del botellón (L) | El inicio se bloquea si el efluente previsto no cabe (con margen del 90 %) |

**El caudal no está en la receta:** cada bomba tiene el suyo, medido en *Calibración → Bombas*. La vista previa
usa esos caudales para calcular:

- τ (residencia) y el tiempo hasta el estado estable (3τ);
- volumen y gramos de cada reactivo;
- efluente total;
- **relación NaHCO₃ / ácido** = `(C_bic · Q_B) / (3 · C_cit · Q_A)`: 1 = equivalencia, < 1 sobra ácido,
  > 1 sobra bicarbonato.

Si las bombas dan caudales distintos (aviso amarillo con más de 5 % de diferencia), corregir con las
concentraciones. Ejemplo: A = 0.30 L/min y B = 0.20 L/min con 0.05 M de cítrico → NaHCO₃ =
3 × 0.05 × 0.30 / 0.20 = **0.225 M** para que la relación sea 1.

**Aplicar receta** la envía al ESP32, que la valida y la guarda en NVS. Solo se puede aplicar **en espera**.
Se puede guardar antes de calibrar las bombas, pero el inicio queda bloqueado hasta calibrarlas.

Preparación de las alimentaciones con la receta por defecto (0.05 M / 0.15 M):

| Alimentación | Por litro |
|---|---|
| A: ácido cítrico | 9.6 g anhidro **o** 10.5 g monohidrato + extracto de col morada |
| B: NaHCO₃ | 12.6 g |

## 5. Calibración de bombas (caudal fijo)

Las bombas giran siempre a la misma velocidad: basta medir cuánto entregan. Hace falta una probeta.

1. Saca la manguera de **salida** de la bomba del reactor y ponla en la probeta (la manguera de entrada sigue
   en su alimentación, para medir con el líquido real).
2. **Calibración → Bombas.** Elige la bomba (A o B) y la **Duración (s)** (p. ej. 60 s).
3. Pulsa **Encender bomba**. El estado pasa a *Calibrando bomba* con cuenta regresiva; la válvula de salida
   queda cerrada. **Abortar** la detiene.
4. Mide los mL recogidos, escríbelos en **mL recogidos** y pulsa **Guardar caudal**. El caudal
   (mL / s → L/min) se guarda en NVS y aparece en la tabla y en la vista previa de la receta.
5. Repite con la otra bomba. Conviene medir 2–3 veces y quedarse con un valor típico.

**Medición a mano** (sin el panel): enciende la bomba con un cronómetro, escribe los segundos en
**Duración (s)** y los mL en **mL recogidos**, y pulsa **Guardar caudal** sin pulsar *Encender bomba*.

**Olvidar caudal** deja la bomba sin calibrar (el inicio se bloquea). Recalibra si cambias de manguera, de
bomba o de alimentación (la viscosidad cambia poco, pero la manguera sí).

## 6. Calibración de pH

Hacen falta buffers de pH 4.00, 7.00 y 10.00, agua destilada y papel absorbente.

1. Conecta la sonda y espera ~1 min. En **Calibración → Sonda de pH** se ve el voltaje del módulo (ya
   multiplicado por el divisor) y la temperatura del DHT11.
2. Enjuaga la sonda, sumérgela en **buffer 7**, espera a que el voltaje se estabilice (±2 mV durante
   ~30 s), elige *7.00* y pulsa **Capturar**.
3. Repite con **4.00** y luego con **10.00** (2 buffers es el mínimo; 3 es mejor). Si recapturas un buffer, se
   reemplaza su punto.
4. Pulsa **Guardar calibración**. El panel muestra la pendiente en mV/pH: con el PH-4502C ronda
   **−170 a −180 mV/pH** (negativa: el voltaje sube al bajar el pH).
5. La calibración queda referida a la temperatura media de los buffers (DHT11); el firmware compensa la
   pendiente con la temperatura durante la corrida.

Valores esperados de voltaje del módulo: ~3.0 V en buffer 4, ~2.5 V en buffer 7, ~2.0 V en buffer 10. Si en
buffer 7 está lejos de 2.5 V, se puede ajustar el potenciómetro de offset del módulo (opcional: la calibración
corrige cualquier offset). Si el voltaje no cambia entre buffers, revisar la sonda y el conector BNC.

Recalibra **antes de cada día de ensayos**. El ADC interno da ~±0.1–0.2 pH; si la lectura salta mucho con las
bombas encendidas, revisar los diodos flyback y las tierras.

## 7. Procedimiento de una corrida

**Antes:**

1. Botellón vacío (≥ 19 L) bajo la salida de líquido; llave de paso en la posición ajustada con agua
   (ver [interfaz-electronica.md §7](interfaz-electronica.md#7-verificación-al-energizar-en-este-orden)).
2. Reactor con **2.5 L de agua destilada** y salida de gas libre (el CO₂ se sigue generando: **nunca** cerrar
   el reactor sin salida de gas).
3. Alimentaciones A y B preparadas en cantidad suficiente (ver la vista previa) y mangueras purgadas.
4. Bombas calibradas, pH calibrado, el panel sin avisos rojos.
5. Ventilar el aula.

**Durante:**

1. **Inicio:** se abre la válvula de salida y arrancan las bombas y el agitador. Se crea un CSV nuevo.
   **No hay flotador:** vigilar el nivel, sobre todo en las primeras corridas.
2. El pH arranca en ~5.5–6 (agua destilada, lectura inestable) y se acerca al valor de estado estable en
   3–5 τ. En la equivalencia, pH ≈ 6.3, de color violeta.
3. **Pausa** para intervenir (las bombas se detienen, la válvula se cierra y el cronómetro se congela).
   **Stop** (pulsar Pausa otra vez) = fin.
4. Al cumplir la duración pasa a **Detenido** y sigue registrando ~2 min.

**Después:**

1. Descarga el CSV (gráfico → *Descargar CSV*, o *Corridas guardadas*).
2. Vacía el botellón, enjuaga el reactor, rellena con agua destilada y pulsa **Reset**.
3. Guarda la sonda de pH en su solución de almacenamiento.

## 8. Formato del CSV

Una línea por segundo mientras se registra, con un encabezado `# corrida N`.

| Columna | Unidad |
|---|---|
| `t_s` | s desde el arranque del ESP32 |
| `pumped_s` | s de bombeo |
| `ph` | — (vacío sin lectura válida) |
| `t_reactor_c` | °C del DHT11 |
| `t_feed_a_c`, `t_feed_b_c` | **vacías** (no hay sondas en las alimentaciones) |
| `flow_a_lpm`, `flow_b_lpm` | L/min: el caudal calibrado si la bomba está encendida, 0 si no |
| `state` | 0 en espera, 1 en marcha, 2 en pausa, 3 detenido, 4 falla, 5 calibrando |
| `faults` | máscara de fallas: 2 = pH sin lectura, 16 = botellón lleno, 32 = pH sin calibrar (1, 4 y 8 ya no se usan) |
