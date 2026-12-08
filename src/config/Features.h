#pragma once
// Funciones opcionales del firmware (se pueden cambiar con -D en platformio.ini).

// Medición de temperatura (DS18B20 por OneWire). Activada. Con 0 no se compila TemperatureArray,
// el pH se compensa a 25 °C fijos y el panel oculta todo lo de temperatura.
#ifndef REACTOR_TEMPERATURE
#define REACTOR_TEMPERATURE 1
#endif

// Medición de CO2 liberado (sensor NDIR + estimador + bomba de aire de barrido). Desactivada: sin
// sensor ni estimador (no hay falla Co2Stale), la bomba de aire no se usa (una receta con aire de
// barrido > 0 se rechaza) y el panel oculta todo lo de CO2. En el firmware real, activarla exige
// además el driver del sensor elegido (ver docs/pendientes-implementacion.md).
#ifndef REACTOR_CO2
#define REACTOR_CO2 0
#endif

namespace features {
constexpr bool kTemperature = REACTOR_TEMPERATURE != 0;
constexpr bool kCo2 = REACTOR_CO2 != 0;
}  // namespace features
