#pragma once
/// @file common.hpp
/// @brief Canonical test data shared across all serialization benchmarks.
///
/// Every benchmark library serializes the SAME logical data at three
/// complexity tiers so that throughput and size comparisons are fair.
///
/// Methodology notes (ensuring comparability):
///   - Google Benchmark handles warm-up, iteration count, and statistics.
///   - Each benchmark calls DoNotOptimize / ClobberMemory to prevent
///     dead-code elimination.
///   - Serialized sizes are reported via state.counters["size"] so they
///     appear in the same output table.
///   - All benchmarks are compiled with identical flags (-O2, LTO off)
///     so the compiler doesn't unfairly advantage one library.

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace bench {

// ── Tiny packet  (~8 bytes of logical data) ──────────────────────────
// Represents the smallest useful message: a tagged, identified command.
struct TinyData {
  uint8_t msg_type = 0x01;
  uint16_t sender_id = 0x1234;
  uint32_t sequence = 0xDEADBEEF;
  uint8_t flags = 0x0F;
};

// ── Medium packet (~26 bytes of logical data) ────────────────────────
// Represents a telemetry / position update with mixed types.
struct MediumData {
  uint8_t msg_type = 0x02;
  uint16_t sender_id = 0x1234;
  uint32_t timestamp = 1714000000;
  float pos_x = 51.5074f;
  float pos_y = -0.1278f;
  float pos_z = 100.5f;
  uint16_t heading = 270;
  uint8_t status = 0x03;
  uint32_t session_id = 0xCAFEBABE;
};

// ── Complex packet (variable-length, ~280 bytes of logical data) ─────
// Represents a framed application message with variable payloads.
inline const std::string &complex_payload() {
  static const std::string s(200, 'X');
  return s;
}
inline const std::vector<uint8_t> &complex_metadata() {
  static const std::vector<uint8_t> v = [] {
    std::vector<uint8_t> m(64);
    for (int i = 0; i < 64; ++i)
      m[i] = static_cast<uint8_t>(i);
    return m;
  }();
  return v;
}
struct ComplexData {
  uint8_t msg_type = 0x03;
  uint16_t sender_id = 0x1234;
  uint32_t timestamp = 1714000000;
  uint8_t priority = 5;
  // payload:  complex_payload()   ~200 bytes
  // metadata: complex_metadata()  ~64  bytes
};

} // namespace bench
