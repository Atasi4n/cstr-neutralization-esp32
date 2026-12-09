#pragma once
// Funciones opcionales del firmware (se pueden cambiar con -D en platformio.ini).

// Medición de temperatura con un DHT11 (un solo punto, rol Reactor). Activada por defecto.
// Con -DREACTOR_TEMPERATURE=0 no se compila Dht11Sensor, el pH se compensa a 25 °C fijos y
// el panel oculta todo lo de temperatura.
#ifndef REACTOR_TEMPERATURE
#define REACTOR_TEMPERATURE 1
#endif

namespace features {
constexpr bool kTemperature = REACTOR_TEMPERATURE != 0;
}  // namespace features
