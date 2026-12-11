#pragma once
// Filtro de mediana de ventana fija para eliminar picos de una señal.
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

  // Mediana de las muestras disponibles, T{} si no hay ninguna.
  T median() const {
    if (count_ == 0) return T{};
    T tmp[N];
    // Las muestras ocupan el inicio del arreglo hasta que se llena.
    for (size_t i = 0; i < count_; ++i) tmp[i] = buf_[i];
    for (size_t i = 1; i < count_; ++i) {  // Ordenamiento por inserción.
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
