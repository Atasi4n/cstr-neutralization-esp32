#pragma once
// Escritor de JSON sobre un buffer fijo (sin heap, sin String). Pensado para el
// broadcast de 1 Hz del panel. NAN/inf se escriben como null.
// Si el buffer no alcanza, ok() == false y el contenido no debe enviarse.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

class JsonWriter {
public:
  JsonWriter(char* buf, size_t cap) : buf_(buf), cap_(cap) {
    if (cap_ > 0) buf_[0] = '\0';
    else ok_ = false;
  }

  JsonWriter& beginObject(const char* key = nullptr) { return open(key, '{'); }
  JsonWriter& endObject() { return close('}'); }
  JsonWriter& beginArray(const char* key = nullptr) { return open(key, '['); }
  JsonWriter& endArray() { return close(']'); }

  JsonWriter& kvS(const char* key, const char* v) { return prefix(key).str(v); }
  JsonWriter& kvB(const char* key, bool v) { return prefix(key).raw(v ? "true" : "false"); }
  JsonWriter& kvNull(const char* key) { return prefix(key).raw("null"); }
  JsonWriter& kvU(const char* key, uint32_t v) {
    prefix(key);
    return fmt("%lu", static_cast<unsigned long>(v));
  }
  JsonWriter& kvI(const char* key, int32_t v) {
    prefix(key);
    return fmt("%ld", static_cast<long>(v));
  }
  JsonWriter& kvF(const char* key, float v, int decimals) { return prefix(key).num(v, decimals); }

  // Valores sueltos dentro de un arreglo.
  JsonWriter& vS(const char* v) { return prefix(nullptr).str(v); }
  JsonWriter& vF(float v, int decimals) { return prefix(nullptr).num(v, decimals); }
  JsonWriter& vU(uint32_t v) {
    prefix(nullptr);
    return fmt("%lu", static_cast<unsigned long>(v));
  }

  bool ok() const { return ok_ && depth_ == 0; }
  size_t length() const { return len_; }
  const char* c_str() const { return buf_; }

private:
  static constexpr int kMaxDepth = 8;

  JsonWriter& open(const char* key, char c) {
    prefix(key);
    put(c);
    if (depth_ >= kMaxDepth) ok_ = false;
    else first_[depth_++] = true;
    return *this;
  }
  JsonWriter& close(char c) {
    if (depth_ > 0) --depth_;
    else ok_ = false;
    return put(c);
  }
  JsonWriter& prefix(const char* key) {
    if (depth_ > 0) {
      if (!first_[depth_ - 1]) put(',');
      first_[depth_ - 1] = false;
    }
    if (key != nullptr) {
      str(key);
      put(':');
    }
    return *this;
  }
  JsonWriter& num(float v, int decimals) {
    if (!std::isfinite(v)) return raw("null");
    return fmt("%.*f", decimals, static_cast<double>(v));
  }
  JsonWriter& str(const char* s) {
    put('"');
    for (const char* p = s ? s : ""; *p; ++p) {
      const char ch = *p;
      if (ch == '"' || ch == '\\') {
        put('\\');
        put(ch);
      } else if (static_cast<unsigned char>(ch) < 0x20) {
        fmt("\\u%04x", static_cast<unsigned>(ch));
      } else {
        put(ch);
      }
    }
    return put('"');
  }
  JsonWriter& raw(const char* s) {
    while (*s) put(*s++);
    return *this;
  }
  JsonWriter& put(char c) {
    if (len_ + 1 >= cap_) {
      ok_ = false;
      return *this;
    }
    buf_[len_++] = c;
    buf_[len_] = '\0';
    return *this;
  }
  template <typename... Args>
  JsonWriter& fmt(const char* f, Args... args) {
    if (!ok_ || len_ >= cap_) {
      ok_ = false;
      return *this;
    }
    const int n = snprintf(buf_ + len_, cap_ - len_, f, args...);
    if (n < 0 || static_cast<size_t>(n) >= cap_ - len_) {
      ok_ = false;
      buf_[len_] = '\0';
      return *this;
    }
    len_ += static_cast<size_t>(n);
    return *this;
  }

  char* buf_;
  size_t cap_;
  size_t len_ = 0;
  bool ok_ = true;
  bool first_[kMaxDepth] = {};
  int depth_ = 0;
};
