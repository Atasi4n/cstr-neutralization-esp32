#include "data/DataLogger.h"

#include <LittleFS.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
constexpr uint32_t kFlushMs = 10000;
constexpr size_t kMinFreeBytes = 32 * 1024;     // margen para no llenar LittleFS
constexpr size_t kStartFreeBytes = 96 * 1024;   // libre deseado al empezar una corrida

// Escribe un float o vacío si es NAN.
int putFloat(char* out, size_t n, float v, int decimals) {
  if (!std::isfinite(v)) return snprintf(out, n, ",");
  return snprintf(out, n, ",%.*f", decimals, static_cast<double>(v));
}

size_t freeBytes() { return LittleFS.totalBytes() - LittleFS.usedBytes(); }

// "run_0007.csv" -> 7 ; otro nombre -> 0
uint32_t runNumberOf(const char* name) {
  const char* base = std::strrchr(name, '/');
  base = base ? base + 1 : name;
  if (std::strncmp(base, "run_", 4) != 0) return 0;
  return static_cast<uint32_t>(std::strtoul(base + 4, nullptr, 10));
}
}  // namespace

void DataLogger::begin() {
  if (!fs_.exists(kRunsDir)) fs_.mkdir(kRunsDir);
}

size_t DataLogger::countRuns() {
  fs::File dir = fs_.open(kRunsDir);
  if (!dir || !dir.isDirectory()) return 0;
  size_t count = 0;
  for (fs::File f = dir.openNextFile(); f; f = dir.openNextFile())
    if (runNumberOf(f.name()) != 0) ++count;
  return count;
}

bool DataLogger::deleteOldestRun() {
  fs::File dir = fs_.open(kRunsDir);
  if (!dir || !dir.isDirectory()) return false;
  uint32_t oldest = 0;
  for (fs::File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    const uint32_t n = runNumberOf(f.name());
    if (n != 0 && (oldest == 0 || n < oldest)) oldest = n;
  }
  dir.close();
  if (oldest == 0) return false;
  char p[32];
  snprintf(p, sizeof p, "%s/run_%04lu.csv", kRunsDir, static_cast<unsigned long>(oldest));
  if (std::strcmp(p, path_) == 0) return false;  // nunca borrar la corrida en curso
  return fs_.remove(p);
}

void DataLogger::startRun(uint32_t runNumber) {
  endRun();
  head_ = 0;
  count_ = 0;
  fsFull_ = false;
  path_[0] = '\0';

  // Dejar lugar: como máximo kMaxRuns − 1 corridas viejas y un mínimo de espacio libre.
  for (int guard = 0; guard < 64; ++guard) {
    size_t remaining = countRuns();
    if (remaining < kMaxRuns && freeBytes() >= kStartFreeBytes) break;
    if (!deleteOldestRun()) break;
  }

  snprintf(path_, sizeof path_, "%s/run_%04lu.csv", kRunsDir, static_cast<unsigned long>(runNumber));
  file_ = fs_.open(path_, "w");
  if (file_) {
    file_.printf("# corrida %lu\n", static_cast<unsigned long>(runNumber));
    file_.print(
        "t_s,pumped_s,ph,t_reactor_c,t_feed_a_c,t_feed_b_c,co2_pct,co2_ml_min,co2_cum_ml,"
        "flow_a_lpm,flow_b_lpm,state,faults\n");
  }
}

void DataLogger::endRun() {
  if (file_) {
    file_.flush();
    file_.close();
  }
}

void DataLogger::append(const Sample& s, uint32_t nowMs) {
  buf_[head_] = s;
  head_ = (head_ + 1) % kCapacity;
  if (count_ < kCapacity) ++count_;

  if (!file_ || fsFull_) return;
  writeCsvLine(s);
  if (nowMs - lastFlushMs_ >= kFlushMs) {
    file_.flush();
    lastFlushMs_ = nowMs;
    // usedBytes() recorre el FS: solo se consulta al hacer flush.
    if (freeBytes() < kMinFreeBytes) fsFull_ = true;  // el buffer en RAM sigue funcionando
  }
}

void DataLogger::writeCsvLine(const Sample& s) {
  char line[192];
  size_t n = 0;
  n += snprintf(line + n, sizeof(line) - n, "%.1f,%.1f", s.tMs / 1000.0, s.pumpedMs / 1000.0);
  n += putFloat(line + n, sizeof(line) - n, s.ph, 3);
  n += putFloat(line + n, sizeof(line) - n, s.tReactorC, 2);
  n += putFloat(line + n, sizeof(line) - n, s.tFeedAC, 2);
  n += putFloat(line + n, sizeof(line) - n, s.tFeedBC, 2);
  n += putFloat(line + n, sizeof(line) - n, s.co2Pct, 2);
  n += putFloat(line + n, sizeof(line) - n, s.co2RateMlMin, 1);
  n += putFloat(line + n, sizeof(line) - n, s.co2CumulativeMl, 1);
  n += putFloat(line + n, sizeof(line) - n, s.flowALpm, 3);
  n += putFloat(line + n, sizeof(line) - n, s.flowBLpm, 3);
  n += snprintf(line + n, sizeof(line) - n, ",%u,%u\n", s.state, s.faults);
  if (n < sizeof(line)) file_.write(reinterpret_cast<const uint8_t*>(line), n);
}
