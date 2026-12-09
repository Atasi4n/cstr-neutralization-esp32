// Pruebas de la decodificación de la trama del DHT11 (util/Dht11Decoder.h).
#include <unity.h>

#include <cstdint>

#include "util/Dht11Decoder.h"

namespace {

// Genera los flancos de bajada que produciría el DHT11 para esos 5 bytes.
size_t synthEdges(const uint8_t b[5], uint32_t out[48], uint32_t zeroUs = 78, uint32_t oneUs = 120) {
  uint32_t t = 1000;
  size_t n = 0;
  out[n++] = t;  // respuesta: 80 us bajo + 80 us alto
  t += 160;
  for (int i = 0; i < 40; ++i) {
    out[n++] = t;  // inicio del bit
    const bool one = (b[i / 8] >> (7 - i % 8)) & 1u;
    t += one ? oneUs : zeroUs;
  }
  out[n++] = t;  // fin de la trama
  return n;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_decodes_valid_frame() {
  const uint8_t frame[5] = {45, 0, 23, 7, static_cast<uint8_t>(45 + 23 + 7)};
  uint32_t edges[48];
  const size_t n = synthEdges(frame, edges);
  TEST_ASSERT_EQUAL(dht11::kEdges, n);
  uint8_t b[5];
  TEST_ASSERT_TRUE(dht11::bytesFromEdges(edges, n, b));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(frame, b, 5);
  float t = 0, rh = 0;
  TEST_ASSERT_TRUE(dht11::parse(b, t, rh));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 23.7f, t);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 45.0f, rh);
}

void test_tolerates_timing_jitter() {
  const uint8_t frame[5] = {60, 0, 28, 0, 88};
  uint32_t edges[48];
  const size_t n = synthEdges(frame, edges, 88, 112);  // latencia de interrupción
  uint8_t b[5];
  TEST_ASSERT_TRUE(dht11::bytesFromEdges(edges, n, b));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(frame, b, 5);
}

void test_negative_temperature() {
  const uint8_t frame[5] = {30, 0, 2, 0x85, static_cast<uint8_t>(30 + 2 + 0x85)};
  float t = 0, rh = 0;
  TEST_ASSERT_TRUE(dht11::parse(frame, t, rh));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -2.5f, t);
}

void test_rejects_bad_checksum_missing_edges_and_bad_timing() {
  const uint8_t bad[5] = {45, 0, 23, 0, 99};
  float t = 0, rh = 0;
  TEST_ASSERT_FALSE(dht11::parse(bad, t, rh));

  const uint8_t zeros[5] = {0, 0, 0, 0, 0};  // línea pegada en bajo
  TEST_ASSERT_FALSE(dht11::parse(zeros, t, rh));

  const uint8_t frame[5] = {45, 0, 23, 0, 68};
  uint32_t edges[48];
  size_t n = synthEdges(frame, edges);
  uint8_t b[5];
  TEST_ASSERT_FALSE(dht11::bytesFromEdges(edges, n - 1, b));  // falta un flanco

  edges[10] += 200;  // un bit imposiblemente largo
  TEST_ASSERT_FALSE(dht11::bytesFromEdges(edges, n, b));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_decodes_valid_frame);
  RUN_TEST(test_tolerates_timing_jitter);
  RUN_TEST(test_negative_temperature);
  RUN_TEST(test_rejects_bad_checksum_missing_edges_and_bad_timing);
  return UNITY_END();
}
