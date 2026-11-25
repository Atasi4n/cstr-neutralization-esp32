#pragma once
// Botones físicos Inicio y Pausa/Stop: empujan comandos a la MISMA cola que la web.
#include "core/Commands.h"
#include "devices/Button.h"

class PhysicalControls {
public:
  PhysicalControls(Button& start, Button& pauseStop, CommandSink& sink)
      : start_(start), pause_(pauseStop), sink_(sink) {}

  void begin() {
    start_.begin();
    pause_.begin();
  }

  void update(uint32_t nowMs) {
    start_.update(nowMs);
    pause_.update(nowMs);
    if (start_.takePressed()) sink_.push(Command::of(CommandType::Start));
    if (pause_.takePressed()) sink_.push(Command::of(CommandType::PauseStop));
  }

private:
  Button& start_;
  Button& pause_;
  CommandSink& sink_;
};
