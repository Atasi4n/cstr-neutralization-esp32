#pragma once
// Registro de muestras: historial reciente en RAM y un CSV por corrida.
#include <FS.h>

#include <cstddef>

#include "data/Sample.h"

class DataLogger {
public:
  static constexpr size_t kCapacity = 600;
  static constexpr size_t kMaxRuns = 10;
  static constexpr const char* kRunsDir = "/runs";

  explicit DataLogger(fs::FS& fs) : fs_(fs) {}

  void begin();                           // Crea la carpeta de corridas.
  void startRun(uint32_t runNumber);      // Abre un CSV nuevo.
  void append(const Sample& s, uint32_t nowMs);
  void endRun();                          // Cierra el CSV.

  size_t size() const { return count_; }
  // El índice 0 es la muestra más vieja.
  const Sample& at(size_t i) const { return buf_[(head_ + kCapacity - count_ + i) % kCapacity]; }
  bool csvOpen() const { return static_cast<bool>(file_); }
  bool csvFull() const { return fsFull_; }
  const char* currentPath() const { return path_; }  // Vacío si no hubo corrida.

private:
  void writeCsvLine(const Sample& s);
  size_t countRuns();
  // Borra la corrida más vieja. Devuelve false si no queda ninguna.
  bool deleteOldestRun();

  fs::FS& fs_;
  fs::File file_;
  Sample buf_[kCapacity] = {};
  size_t head_ = 0;   // Próxima posición a escribir.
  size_t count_ = 0;
  uint32_t lastFlushMs_ = 0;
  bool fsFull_ = false;
  char path_[32] = "";
};
