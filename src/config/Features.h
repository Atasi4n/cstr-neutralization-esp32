#pragma once
// Funciones opcionales del firmware, configurables con -D en platformio.ini.
// REACTOR_TEMPERATURE activa la medición de temperatura con el DHT11.

#ifndef REACTOR_TEMPERATURE
#define REACTOR_TEMPERATURE 1
#endif

namespace features {
constexpr bool kTemperature = REACTOR_TEMPERATURE != 0;
}  // namespace features
