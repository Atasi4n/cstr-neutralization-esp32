#pragma once
// Filtro de mediana de ventana fija (sin memoria dinámica).
// Uso típico: quitar picos de la sonda de pH causados por burbujas.
#include <cstddef>

template <typename T, size_t N>
class MedianFilter {
  static_assert(N > 0, "MedianFilter necesita N > 0");

public:
  void push(T value) {
    buf_[head_] = value;
    head_ = (head_ + 1) % N;
    if (count_ < N) ++count_;
  }

  void clear() {
    head_ = 0;
    count_ = 0;
  }

  bool empty() const { return count_ == 0; }
  bool full() const { return count_ == N; }
  size_t size() const { return count_; }

  // Mediana de las muestras disponibles. Con cantidad par devuelve el promedio
  // de las dos centrales. Sin muestras devuelve T{}.
  T median() const {
    if (count_ == 0) return T{};
    T tmp[N];
    // Mientras no esté lleno, las muestras ocupan [0, count_) porque head_ empieza en 0.
    for (size_t i = 0; i < count_; ++i) tmp[i] = buf_[i];
    for (size_t i = 1; i < count_; ++i) {  // inserción: N es chico
      T key = tmp[i];
      size_t j = i;
      while (j > 0 && tmp[j - 1] > key) {
        tmp[j] = tmp[j - 1];
        --j;
      }
      tmp[j] = key;
    }
    const size_t mid = count_ / 2;
    if (count_ % 2 == 1) return tmp[mid];
    return (tmp[mid - 1] + tmp[mid]) / 2;
  }

private:
  T buf_[N] = {};
  size_t head_ = 0;
  size_t count_ = 0;
};
