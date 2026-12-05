#pragma once
// Registro de muestras:
//  - buffer circular en RAM (~10 min a 1 Hz) para el historial del panel
//  - un CSV por corrida en LittleFS (/runs/run_NNNN.csv), con flush cada ~10 s
//  - se conservan las últimas kMaxRuns corridas; las más viejas se borran al empezar otra
//    o si falta espacio.
// No se guardan horas completas en RAM (no cabe con Wi-Fi activo).
#include <FS.h>

#include <cstddef>

#include "data/Sample.h"

class DataLogger {
public:
  static constexpr size_t kCapacity = 600;
  static constexpr size_t kMaxRuns = 10;
  static constexpr const char* kRunsDir = "/runs";

  explicit DataLogger(fs::FS& fs) : fs_(fs) {}

  void begin();                           // crea /runs si no existe
  void startRun(uint32_t runNumber);      // vacía el buffer y abre un CSV nuevo
  void append(const Sample& s, uint32_t nowMs);
  void endRun();                          // cierra el CSV

  size_t size() const { return count_; }
  // i = 0 es la muestra más vieja del buffer.
  const Sample& at(size_t i) const { return buf_[(head_ + kCapacity - count_ + i) % kCapacity]; }
  bool csvOpen() const { return static_cast<bool>(file_); }
  bool csvFull() const { return fsFull_; }
  const char* currentPath() const { return path_; }  // "" si no hubo corrida

private:
  void writeCsvLine(const Sample& s);
  size_t countRuns();
  // Borra la corrida más vieja (número más bajo). false si no queda ninguna.
  bool deleteOldestRun();

  fs::FS& fs_;
  fs::File file_;
  Sample buf_[kCapacity] = {};
  size_t head_ = 0;   // próxima posición a escribir
  size_t count_ = 0;
  uint32_t lastFlushMs_ = 0;
  bool fsFull_ = false;
  char path_[32] = "";
};
