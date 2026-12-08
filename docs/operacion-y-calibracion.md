# Operación y calibración

Uso del panel, calibraciones y procedimiento de una corrida. Para conectarte al panel, ver
[instalacion.md §4](instalacion.md#4-abrir-el-panel).

> Con el módulo de relés, la calibración de bombas cambia: el duty queda fijo en 100 % y solo se mide el
> caudal. Esta guía describe el firmware **actual** (PWM). Las diferencias con relés se marcan con **[relé]**.

---

## 1. El panel

| Sección | Qué muestra o hace |
|---|---|
| Encabezado | Estado (En espera, En marcha, En pausa, Detenido, FALLA, Calibrando bomba), conexión, insignia SIMULACIÓN |
| Avisos | Banda roja: fallas activas, o motivo de inicio bloqueado. Banda amarilla: bombas o pH sin calibrar |
| Control | Inicio, Pausa, Reset; tiempo bombeado y restante |
| Métricas | pH con el color esperado de la col morada, temperatura y ΔT, CO₂ liberado y acumulado (solo con `REACTOR_CO2=1`), caudales A/B |
| Gráfico | pH (y CO₂, si está activado) en función del tiempo de la corrida actual; enlace al CSV |
| Receta | Parámetros, vista previa de consumos y CO₂ teórico, Aplicar / Descartar |
| Corridas guardadas | Últimas 10 corridas en CSV para descargar |
| Calibración | Bombas y sonda de pH (solo en espera) |
| Simulación | Solo en `sim`: fallas provocadas |

Los botones **físicos** hacen lo mismo que los de la web.

## 2. Estados y botones

```
 En espera ──Inicio──► En marcha ──Pausa──► En pausa ──Pausa──► Detenido ──Reset──► En espera
                          ▲                     │
                          └──────Inicio─────────┘
 cualquiera ──falla──► FALLA ──Reset (falla resuelta)──► En espera
 En espera ──Correr bomba──► Calibrando bomba ──(tiempo cumplido o Pausa)──► En espera
```

- **En pausa:** las bombas se apagan. El agitador y el registro siguen, y el cronómetro de bombeo se congela.
- **Detenido:** el registro continúa ~2 min para capturar la cola de CO₂.
- **La duración cuenta solo el tiempo de bombeo.**
- **Reset** solo después de **vaciar el botellón y rellenar el reactor con 2.5 L de agua destilada**: pone a
  cero los totales de efluente y CO₂.
- En **En espera**, una falla (p. ej. sin 12 V) **no** lleva a FALLA: solo bloquea el inicio.

## 3. Fallas

| Falla (panel) | Causa | Qué hacer |
|---|---|---|
| nivel alto | El flotador se abrió (nivel alto o cable cortado) | Revisar el rebose y el cable; bajar el nivel; Reset |
| sin 12 V | Interruptor general apagado, fusible quemado o fuente apagada | Restablecer los 12 V; Reset |
| pH sin lectura | Más de 10 s sin pH válido: sonda desconectada, ADS1115, fuera de 0–14 o sin calibrar | Revisar el cableado y la calibración |
| CO2 sin lectura | Más de 10 s sin lectura de CO₂ (solo si hay sensor) | Revisar el sensor y su calentamiento |
| botellon lleno | El efluente llegó al 90 % de la capacidad configurada | Vaciar el botellón; Reset |

Ante cualquier falla **se apagan todos los actuadores** y la falla queda registrada hasta el Reset.

## 4. Receta

| Campo | Significado |
|---|---|
| Caudal por bomba (L/min) | Mismo caudal en A y B. **[relé]** Lo fija la bomba: usa el caudal calibrado |
| Duración de bombeo (min) | Tiempo total con las bombas encendidas |
| Ácido cítrico en A (M) | Concentración de la alimentación A |
| NaHCO₃ en B (M) | Para neutralizar exactamente: 3 × la del cítrico |
| Capacidad del botellón (L) | El inicio se bloquea si el efluente previsto no cabe (con margen del 90 %) |
| Aire de barrido (L/min) | Solo con CO₂ activado y arquitectura de barrido; 0 = sin barrido. Oculto si el CO₂ está desactivado |

Al cambiar un valor, la vista previa calcula:

- τ y el tiempo hasta el estado estable;
- volumen y masa de cada reactivo;
- efluente total;
- CO₂ teórico (tasa, total y liberable).

**Aplicar receta** la envía al ESP32, que la valida, la guarda en NVS y la usa desde la próxima corrida.
Solo se puede aplicar **en espera**.

Preparación de las alimentaciones con la receta por defecto (0.05 M / 0.15 M):

| Alimentación | Por litro |
|---|---|
| A: ácido cítrico | 9.6 g anhidro **o** 10.5 g monohidrato + extracto de col morada |
| B: NaHCO₃ | 12.6 g |

## 5. Calibración de bombas

Hace falta una probeta y desconectar la salida de la bomba del reactor.

1. **Calibración → Bombas.** Elige la bomba (A, B o aire).
2. Elige **Duty (%)** y **Duración (s)** (p. ej. 60 s) y pulsa **Correr bomba**. El estado pasa a
   *Calibrando bomba*, con cuenta regresiva. **Pausa** la aborta.
3. Mide los mL recogidos, escríbelos en **mL recogidos** y pulsa **Agregar punto**.
4. Repite con **al menos 2 duties distintos** (p. ej. 40 %, 70 % y 100 %).
5. Ajusta el **Duty mínimo de arranque** (el duty por debajo del cual la bomba no gira) y pulsa
   **Guardar calibración**. Se guarda en NVS y se usa en la siguiente corrida.

**[relé]** Duty fijo de 100 %: un solo punto (encendida 60 s → mL) da el caudal de la bomba. Repite 2–3
veces y promedia.

## 6. Calibración de pH

Hacen falta buffers de pH 4.00, 7.00 y 10.00, agua destilada y papel absorbente.

1. Conecta la sonda y espera ~1 min. En **Calibración → Sonda de pH** se ve el voltaje actual.
2. Enjuaga la sonda, sumérgela en **buffer 7**, espera a que el voltaje se estabilice (±1 mV durante
   ~30 s), elige *7.00* y pulsa **Capturar**.
3. Repite con **4.00** y luego con **10.00** (2 buffers es el mínimo; 3 es mejor). Si recapturas un
   buffer, se reemplaza su punto.
4. Pulsa **Guardar calibración**. El panel muestra la pendiente en mV/pH (ideal ≈ −59 mV/pH en la sonda;
   con el módulo amplificador y el divisor será otro valor, pero siempre negativo y estable).
5. La calibración guarda la temperatura media de los buffers (sonda del reactor sumergida junto a la de pH)
   y luego compensa la pendiente con la temperatura del reactor. Sin sonda del reactor se usan 25 °C.

### 6.1 Sondas de temperatura

En **Calibración → Sondas de temperatura** aparece cada DS18B20 detectada con su dirección y su lectura.
Para saber cuál es cuál, calienta una con la mano y mira qué lectura sube. Elige su rol (reactor,
alimentación A o B): se aplica al instante y se guarda en NVS. La métrica **Temperatura reactor** muestra
T y, si hay sondas de alimentación, **ΔT** respecto a su promedio.

Recalibra **antes de cada día de ensayos**. Si la pendiente cambia mucho de una vez a otra, la sonda está
envejecida o sucia.

## 7. Procedimiento de una corrida

**Antes:**

1. Botellón vacío (≥ 19 L) bajo la salida del rebose.
2. Reactor con **2.5 L de agua destilada**, tapa cerrada, salida de gas libre (**nunca** con válvula
   cerrada) y trampa en U en la salida líquida.
3. Alimentaciones A y B preparadas en cantidad suficiente (ver la vista previa) y mangueras purgadas.
4. Interruptor general encendido; el panel sin avisos rojos.
5. pH calibrado; las bombas calibradas al menos una vez.
6. Ventilar el aula.

**Durante:**

1. **Inicio:** arrancan las bombas, el agitador y el aire (si hay barrido). Se crea un CSV nuevo.
2. El pH arranca en ~5.5–6 (agua destilada, lectura inestable) y se acerca al valor de estado estable en
   3–5 τ. En la equivalencia, pH ≈ 6.3, de color violeta.
3. **Pausa** para intervenir (las bombas se detienen y la relación tiempo/caudal se conserva).
   **Pausa** otra vez = fin.
4. Al cumplir la duración pasa a **Detenido** y sigue registrando ~2 min.

**Después:**

1. Descarga el CSV (gráfico → *Descargar CSV*, o *Corridas guardadas*).
2. Vacía el botellón, enjuaga el reactor, rellena con agua destilada y pulsa **Reset**.
3. Guarda la sonda de pH en su solución de almacenamiento.

## 8. Formato del CSV

Una fila por segundo (`/runs/run_NNNN.csv`):

| Columna | Unidad |
|---|---|
| `t_s` | s desde el arranque del ESP32 |
| `pumped_s` | s de bombeo |
| `ph` | — |
| `t_reactor_c`, `t_feed_a_c`, `t_feed_b_c` | °C (vacías si falta la sonda de ese rol) |
| `co2_pct` | % en el gas |
| `co2_ml_min`, `co2_cum_ml` | mL/min, mL (las tres columnas de CO₂ quedan vacías con el CO₂ desactivado) |
| `flow_a_lpm`, `flow_b_lpm` | L/min |
| `state`, `faults` | código de estado y máscara de fallas (1 nivel alto, 2 pH, 4 CO₂, 8 sin 12 V, 16 botellón) |
