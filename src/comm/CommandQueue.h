#pragma once
// Cola de comandos entre el servidor web y el ciclo principal, que corren en
// tareas distintas.
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "core/Commands.h"

class CommandQueue : public CommandSource, public CommandSink {
public:
  bool begin() {
    handle_ = xQueueCreateStatic(kDepth, sizeof(Command), storage_, &queueBuffer_);
    return handle_ != nullptr;
  }

  bool push(const Command& cmd) override {
    return handle_ != nullptr && xQueueSend(handle_, &cmd, 0) == pdTRUE;
  }

  bool pop(Command& out) override {
    return handle_ != nullptr && xQueueReceive(handle_, &out, 0) == pdTRUE;
  }

private:
  static constexpr UBaseType_t kDepth = 16;
  uint8_t storage_[kDepth * sizeof(Command)];
  StaticQueue_t queueBuffer_;
  QueueHandle_t handle_ = nullptr;
};
