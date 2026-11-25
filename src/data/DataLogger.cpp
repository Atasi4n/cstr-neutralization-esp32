#include "data/DataLogger.h"

#include <LittleFS.h>

#include <cmath>
#include <cstdio>

namespace {
constexpr uint32_t kFlushMs = 10000;
constexpr size_t kMinFreeBytes = 32 * 1024;  // margen para no llenar LittleFS

// Escribe un float o vacío si es NAN.
int putFloat(char* out, size_t n, float v, int decimals) {
  if (!std::isfinite(v)) return snprintf(out, n, ",");
  return snprintf(out, n, ",%.*f", decimals, static_cast<double>(v));
}
}  // namespace

void DataLogger::startRun(uint32_t runId) {
  endRun();
  head_ = 0;
  count_ = 0;
  fsFull_ = false;
  file_ = fs_.open(kCsvPath, "w");
  if (file_) {
    file_.printf("# corrida %lu\n", static_cast<unsigned long>(runId));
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
    if (LittleFS.totalBytes() - LittleFS.usedBytes() < kMinFreeBytes) fsFull_ = true;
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
