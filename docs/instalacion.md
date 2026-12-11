# Guía de instalación

Cómo preparar la PC, compilar el firmware, cargarlo en el ESP32 y abrir el panel. Está escrita para
Windows; en Linux y macOS los pasos son iguales salvo los drivers USB y el compilador de las pruebas.

## 1. Herramientas

| Herramienta | Para qué | Obligatoria |
|---|---|---|
| [VS Code](https://code.visualstudio.com/) + extensión **PlatformIO IDE** | Compilar y cargar | Sí (o PlatformIO por línea de comandos) |
| Git | Clonar el repositorio | Sí |
| Driver USB-serie (CP210x o CH340, según el chip de la placa) | Que Windows vea el puerto COM | Sí, si la placa no aparece |
| MSYS2 con gcc UCRT64 | Pruebas `pio test -e native` en Windows | Solo para las pruebas |
| Node.js ≥ 18 | Servidor simulado del panel (`tools/panel-mock.mjs`) | Opcional |

### 1.1 PlatformIO

1. Instala VS Code y, desde Extensiones, **PlatformIO IDE**. La primera vez descarga su propio Python y
   sus herramientas, lo que tarda unos minutos.
2. Opcional, para usar `pio` en una terminal: agrega `%USERPROFILE%\.platformio\penv\Scripts` al `PATH`
   del usuario.

La plataforma **pioarduino** (Arduino core 3.x) y las librerías se descargan solas la primera vez que
compilas: `platformio.ini` las fija a una versión. No hace falta instalarlas a mano.

### 1.2 Driver USB

Conecta el ESP32 y revisa el **Administrador de dispositivos → Puertos (COM y LPT)**. Si aparece un
dispositivo desconocido, mira el chip que está junto al conector USB:

- **CP2102 / CP2104**: instala el driver "CP210x USB to UART Bridge VCP" de Silicon Labs.
- **CH340 / CH341**: instala el driver CH340 de WCH.

Usa un cable USB **de datos**; algunos solo cargan.

### 1.3 Compilador para las pruebas nativas (Windows)

Las pruebas de la lógica corren en la PC y necesitan `gcc`:

1. Instala [MSYS2](https://www.msys2.org/) (por ejemplo en `%USERPROFILE%\msys64`).
2. En la terminal **MSYS2 UCRT64**, ejecuta `pacman -S mingw-w64-ucrt-x86_64-gcc`.
   - Si `pacman` da el error *"signature … unknown trust"*, ejecuta antes `pacman-key --init` y
     `pacman-key --populate msys2`.
3. Agrega `%USERPROFILE%\msys64\ucrt64\bin` al `PATH` del usuario y abre una terminal nueva.
4. Comprueba que funciona con `gcc --version`.

## 2. Obtener el código

```bash
git clone https://github.com/Atasi4n/cstr-neutralization-esp32.git
cd cstr-neutralization-esp32
```

Abre la carpeta en VS Code: PlatformIO detecta `platformio.ini`.

### Clave del Wi-Fi (opcional)

Por defecto el ESP32 crea la red `Reactor-CSTR` con la clave `reactor-cstr`. Para cambiarla sin versionarla,
crea `src/config/Secrets.h` (está en `.gitignore`):

```cpp
#pragma once
namespace secrets {
constexpr const char* kApSsid = "MiReactor";
constexpr const char* kApPassword = "una-clave-larga";  // WPA2: mínimo 8 caracteres
}
```

## 3. Compilar y cargar

Elige el entorno según lo que quieras hacer:

| Entorno | Cuándo usarlo |
|---|---|
| `sim` | Sin sensores: solo el ESP32 por USB. Todo el panel funciona con el modelo simulado. |
| `esp32dev` | Con el circuito real conectado (ver [interfaz-electronica.md](interfaz-electronica.md)). |
| `esp32dev-diagram` | Con relés cableados a GPIO25/26/27/14, como en el diagrama eléctrico. |

En VS Code usa la barra de PlatformIO (selector de entorno, ✓ Build, → Upload). Por terminal:

```bash
pio run -e sim                  # compilar
pio run -e sim -t uploadfs      # 1) subir el panel (carpeta data/) a LittleFS
pio run -e sim -t upload        # 2) subir el firmware
pio device monitor              # 3) ver el log (115200 baudios; salir con Ctrl+C)
```

- **`uploadfs` solo hace falta** la primera vez y cada vez que cambie algo en `data/`. Si te lo saltas,
  el firmware corre pero el panel responde *404*.
- Para el firmware real cambia `sim` por `esp32dev`, que es el entorno por defecto.
- Si IN1–IN4 están conectados a GPIO25/26/27/14, usa `pio run -e esp32dev-diagram -t upload`.
  Confirma los GPIO del montaje antes de cargar el firmware.
- Si la carga se queda en `Connecting....`, mantén pulsado **BOOT** en la placa hasta que empiece a escribir.

En el monitor debería verse algo así:

```
[reactor] arranque (SIMULACION)
[reactor] AP "Reactor-CSTR" en http://192.168.4.1
```

## 4. Abrir el panel

1. Conéctate desde la PC o el celular a la red **`Reactor-CSTR`**. Avisará que no hay internet; es normal.
2. Abre **http://192.168.4.1**.
3. La esquina superior debe decir **conectado**. En `sim` también aparece la insignia **SIMULACIÓN**.

El panel no necesita internet: Chart.js se sirve comprimido desde el propio ESP32.

## 5. Pruebas y herramientas en la PC

```bash
pio test -e native              # 69 pruebas de la lógica (necesita gcc)
node tools/panel-mock.mjs       # panel simulado en http://localhost:8080 (sin ESP32)
```

El servidor simulado imita la API del firmware y corre el modelo 10 veces más rápido. Sirve para trabajar
en `data/index.html` y `data/app.js` sin tener que cargar nada en la placa.

## 6. Activar funciones opcionales

| Función | Cómo | Por defecto |
|---|---|---|
| Temperatura (DHT11) | Para quitarla: `build_flags = ... -DREACTOR_TEMPERATURE=0` en `platformio.ini` | Activada |
| Simulación | Entorno `sim` | — |

## 7. Problemas comunes

| Síntoma | Causa probable | Solución |
|---|---|---|
| No aparece el puerto COM | Falta el driver o el cable es solo de carga | Instala el driver CP210x/CH340 y cambia el cable |
| `A fatal error occurred: Failed to connect` | La placa no entró en modo carga | Mantén pulsado BOOT durante `Connecting...` |
| Panel con *404* o en blanco | No se subió LittleFS | `pio run -e <env> -t uploadfs` |
| `ERROR: LittleFS no monta` en el log | Partición vacía o corrupta | Se formatea sola; luego `uploadfs` |
| Panel: "pH sin lectura" o voltaje "—" | Po desconectado, módulo sin 5 V, capacitor de GPIO34 en serie | Ver [interfaz-electronica.md §4.1](interfaz-electronica.md#41-sensor-de-ph-ph-4502c--gpio34) |
| Aviso "pH sin calibrar" e inicio bloqueado | Falta la calibración de pH | Ver [operacion-y-calibracion.md](operacion-y-calibracion.md) |
| `pio test` dice que no encuentra `gcc` | MSYS2 no está en el `PATH` | Agrega `msys64\ucrt64\bin` y abre otra terminal |
| La extensión vuelve a dejar `.gitignore` en 5 líneas | PlatformIO lo regenera | `git restore .gitignore` |
| El puerto está ocupado al cargar | El monitor serie sigue abierto | Cierra el monitor antes de `upload` |
