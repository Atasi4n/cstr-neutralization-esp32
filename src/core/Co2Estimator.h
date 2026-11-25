#pragma once
// Strategy para estimar el CO2 LIBERADO a la fase gas (no el total producido:
// parte sale disuelta por la salida líquida). Ver CLAUDE.md §4.
#include <cstdint>

class Co2Estimator {
public:
  virtual void update(uint32_t nowMs) = 0;
  virtual float rateMlMin() const = 0;     // caudal de CO2 instantáneo
  virtual float cumulativeMl() const = 0;  // acumulado desde reset()
  virtual bool valid() const = 0;          // la última estimación usó lecturas sanas
  virtual void reset() = 0;                // nueva corrida
  virtual ~Co2Estimator() = default;
};

// Integrador común: rectángulo con el último caudal calculado.
class Co2EstimatorBase : public Co2Estimator {
public:
  void update(uint32_t nowMs) override;
  float rateMlMin() const override { return rate_; }
  float cumulativeMl() const override { return cumulative_; }
  bool valid() const override { return valid_; }
  void reset() override {
    rate_ = 0.0f;
    cumulative_ = 0.0f;
    valid_ = false;
    haveLast_ = false;
  }

protected:
  // Devuelve false si no hay lectura confiable; en ese caso no se integra.
  virtual bool computeRate(float& rateMlMin) const = 0;

private:
  float rate_ = 0.0f;
  float cumulative_ = 0.0f;
  bool valid_ = false;
  bool haveLast_ = false;
  uint32_t lastMs_ = 0;
};
