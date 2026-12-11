# Arquitectura del firmware

El firmware está ordenado en **capas**. Cada capa usa solo la que está debajo: las órdenes bajan desde el
panel web hasta los relés, y las lecturas de los sensores suben hasta el panel. `ReactorApp` crea un objeto
de cada clase al arrancar y los conecta entre sí.

## Navegador

Lo que corre en el celular o la PC, servido por el propio ESP32 por Wi-Fi (`Reactor-CSTR`, http://192.168.4.1).

| Integrante | Qué hace |
|---|---|
| Panel (`index.html`, `app.js`) | Operación normal: Inicio/Pausa/Reset, gráfico de pH, receta, calibraciones, CSV |
| Prueba de componentes (`componentes.html`, `componentes.js`) | Encender y apagar cada relé a mano para revisar el cableado |

## Interfaz

Recibe las órdenes del usuario. **No toca el hardware**: solo deja órdenes en la cola.

| Integrante | Qué hace |
|---|---|
| `WebPanel` | Servidor web: entrega las páginas, recibe las órdenes (REST) y envía el estado cada segundo (WebSocket) |
| `CommandQueue` | Cola de órdenes. El servidor web corre en otra tarea del ESP32, así que todo pasa por aquí para no pisarse |
| `SerialConsole` | Comandos de texto por USB para diagnóstico (`st`, `inicio`, `rele a 1`, …) |
| `PanelJson` | Arma los mensajes JSON que recibe el panel |

## Dominio

Las reglas del proceso. Es el "cerebro" y no depende del ESP32, por eso se prueba en la PC.

| Integrante | Qué hace |
|---|---|
| `ReactorController` | Máquina de estados (en espera, en marcha, en pausa, detenido, falla, calibrando, prueba de componentes). Es el **único** que enciende o apaga relés |
| `SafetyMonitor` | Detecta fallas: pH sin calibrar o sin lectura, botellón lleno |
| `ProcessCalculator` | Calcula τ, consumo de reactivos, efluente y relación estequiométrica; valida la receta |
| `Recipe` | Duración de bombeo, concentraciones y capacidad del botellón |

## Datos

Guarda lo que hay que conservar.

| Integrante | Qué hace |
|---|---|
| `Sample` | Una muestra por segundo: pH, temperatura, caudales, estado y fallas |
| `DataLogger` | Guarda las muestras en un CSV por corrida (se conservan las últimas 10) |
| `SettingsStore` | Guarda calibraciones y receta en la memoria del ESP32: sobreviven a un reinicio |

## Dispositivos

Convierten señales eléctricas en magnitudes físicas, y al revés.

| Integrante | Qué hace |
|---|---|
| `Pump` (×2) | Bomba A y B: encendida/apagada, con su caudal medido en la calibración; cuenta los litros bombeados |
| `Stirrer` | Agitador: encendido/apagado |
| `RelayValve` | Válvula de salida: abierta/cerrada |
| `PhSensor` | Lee el voltaje del módulo de pH, filtra picos y lo convierte a pH con la calibración y la temperatura |
| `Dht11Sensor` | Lee la temperatura del DHT11 cada 2 s, sin trabar el programa |

## HAL (acceso al ESP32)

La única parte que habla directo con los pines.

| Integrante | Qué hace |
|---|---|
| `DigitalOut` | Maneja la salida de cada relé (pin a 0 V = relé activado; suelto = relé apagado) |
| `AnalogIn` | Lee el voltaje del pin del pH (promedio de varias lecturas) |
| ESP-IDF | Para el DHT11 se usan directamente el temporizador y la interrupción del ESP32 |

## Hardware

| Componente | Pin |
|---|---|
| Relé 1 (bomba A), relé 2 (bomba B), relé 3 (agitador), relé 4 (válvula) | GPIO 23, 22, 21, 19 |
| Módulo de pH PH-4502C (por divisor 10k/10k) | GPIO34 |
| DHT11 | GPIO18 |

## Por qué está separado así

- **Cambiar un componente** (otro sensor, otro relé) es tocar una clase de *Dispositivos* o *HAL* y una línea en
  `ReactorApp`, sin cambiar las reglas del proceso.
- **Un solo lugar mueve los actuadores** (`ReactorController`): el panel, la consola o una falla nunca encienden
  un relé por su cuenta, así no hay órdenes contradictorias.
- **Las reglas se prueban en la PC** sin el reactor (`pio test -e native`), porque *Dominio* no depende del ESP32.

Detalle completo en [CLAUDE.md](../CLAUDE.md).
