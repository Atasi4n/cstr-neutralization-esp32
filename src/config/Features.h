#pragma once
// Funciones opcionales del firmware (se pueden cambiar con -D en platformio.ini).

// Medición de temperatura (DS18B20 por OneWire). Activada. Con 0 no se compila TemperatureArray,
// el pH se compensa a 25 °C fijos y el panel oculta todo lo de temperatura.
#ifndef REACTOR_TEMPERATURE
#define REACTOR_TEMPERATURE 1
#endif

namespace features {
constexpr bool kTemperature = REACTOR_TEMPERATURE != 0;
}  // namespace features
