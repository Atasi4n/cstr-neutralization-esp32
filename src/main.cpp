// Punto de entrada del firmware: delega todo en ReactorApp.

#include <Arduino.h>

#include "ReactorApp.h"

ReactorApp app;

void setup() { app.begin(); }
void loop() { app.update(); }
