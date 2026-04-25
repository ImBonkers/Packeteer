#include "common.hpp"
#include <benchmark/benchmark.h>
#include <cstring>
#include <vector>

// ── Packed structs — theoretical speed floor ─────────────────────────
// These are raw memcpy of packed structs with NO endian conversion,
// NO framing, NO integrity checks. This is the absolute baseline.

#pragma pack(push, 1)
struct TinyWire {
  uint8_t msg_type;
  uint16_t sender_id;
  uint32_t sequence;
  uint8_t flags;
};
static_assert(sizeof(TinyWire) == 8);

struct MediumWire {
  uint8_t msg_type;
  uint16_t sender_id;
  uint32_t timestamp;
  float pos_x;
  float pos_y;
  float pos_z;
  uint16_t heading;
  uint8_t status;
  uint32_t session_id;
};
static_assert(sizeof(MediumWire) == 26);

struct ComplexWireHeader {
  uint8_t msg_type;
  uint16_t sender_id;
  uint32_t timestamp;
  uint8_t priority;
  uint16_t payload_len;
  uint16_t metadata_len;
  // followed by payload bytes, then metadata bytes
};
static_assert(sizeof(ComplexWireHeader) == 12);
#pragma pack(pop)

// ── Serialize benchmarks ─────────────────────────────────────────────

static void BM_Memcpy_Serialize_Tiny(benchmark::State &state) {
  bench::TinyData d;
  TinyWire wire{d.msg_type, d.sender_id, d.sequence, d.flags};
  std::vector<uint8_t> buf(sizeof(TinyWire));
  for (auto _ : state) {
    std::memcpy(buf.data(), &wire, sizeof(TinyWire));
    benchmark::DoNotOptimize(buf.data());
  }
  state.counters["size"] = sizeof(TinyWire);
  state.SetBytesProcessed(state.iterations() * sizeof(TinyWire));
}

static void BM_Memcpy_Serialize_Medium(benchmark::State &state) {
  bench::MediumData d;
  MediumWire wire{d.msg_type, d.sender_id, d.timestamp, d.pos_x,     d.pos_y,
                  d.pos_z,    d.heading,   d.status,    d.session_id};
  std::vector<uint8_t> buf(sizeof(MediumWire));
  for (auto _ : state) {
    std::memcpy(buf.data(), &wire, sizeof(MediumWire));
    benchmark::DoNotOptimize(buf.data());
  }
  state.counters["size"] = sizeof(MediumWire);
  state.SetBytesProcessed(state.iterations() * sizeof(MediumWire));
}

static void BM_Memcpy_Serialize_Complex(benchmark::State &state) {
  bench::ComplexData d;
  const auto &payload = bench::complex_payload();
  const auto &metadata = bench::complex_metadata();
  ComplexWireHeader hdr{d.msg_type,
                        d.sender_id,
                        d.timestamp,
                        d.priority,
                        static_cast<uint16_t>(payload.size()),
                        static_cast<uint16_t>(metadata.size())};
  std::vector<uint8_t> buf;
  buf.reserve(sizeof(ComplexWireHeader) + payload.size() + metadata.size());
  for (auto _ : state) {
    buf.clear();
    buf.resize(sizeof(ComplexWireHeader) + payload.size() + metadata.size());
    uint8_t *p = buf.data();
    std::memcpy(p, &hdr, sizeof(hdr));
    p += sizeof(hdr);
    std::memcpy(p, payload.data(), payload.size());
    p += payload.size();
    std::memcpy(p, metadata.data(), metadata.size());
    benchmark::DoNotOptimize(buf.data());
  }
  state.counters["size"] = static_cast<double>(
      sizeof(ComplexWireHeader) + payload.size() + metadata.size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

// ── Deserialize benchmarks ───────────────────────────────────────────

static void BM_Memcpy_Deserialize_Tiny(benchmark::State &state) {
  TinyWire wire{0x01, 0x1234, 0xDEADBEEF, 0x0F};
  uint8_t buf[sizeof(TinyWire)];
  std::memcpy(buf, &wire, sizeof(wire));
  for (auto _ : state) {
    TinyWire out;
    std::memcpy(&out, buf, sizeof(out));
    benchmark::DoNotOptimize(out);
  }
  state.SetBytesProcessed(state.iterations() * sizeof(TinyWire));
}

static void BM_Memcpy_Deserialize_Medium(benchmark::State &state) {
  bench::MediumData d;
  MediumWire wire{d.msg_type, d.sender_id, d.timestamp, d.pos_x,     d.pos_y,
                  d.pos_z,    d.heading,   d.status,    d.session_id};
  uint8_t buf[sizeof(MediumWire)];
  std::memcpy(buf, &wire, sizeof(wire));
  for (auto _ : state) {
    MediumWire out;
    std::memcpy(&out, buf, sizeof(out));
    benchmark::DoNotOptimize(out);
  }
  state.SetBytesProcessed(state.iterations() * sizeof(MediumWire));
}

static void BM_Memcpy_Deserialize_Complex(benchmark::State &state) {
  const auto &payload = bench::complex_payload();
  const auto &metadata = bench::complex_metadata();
  ComplexWireHeader hdr{0x03,
                        0x1234,
                        1714000000,
                        5,
                        static_cast<uint16_t>(payload.size()),
                        static_cast<uint16_t>(metadata.size())};
  std::vector<uint8_t> buf(sizeof(hdr) + payload.size() + metadata.size());
  std::memcpy(buf.data(), &hdr, sizeof(hdr));
  std::memcpy(buf.data() + sizeof(hdr), payload.data(), payload.size());
  std::memcpy(buf.data() + sizeof(hdr) + payload.size(), metadata.data(),
              metadata.size());

  for (auto _ : state) {
    ComplexWireHeader out_hdr;
    std::memcpy(&out_hdr, buf.data(), sizeof(out_hdr));
    std::string out_payload(
        reinterpret_cast<const char *>(buf.data() + sizeof(out_hdr)),
        out_hdr.payload_len);
    std::vector<uint8_t> out_meta(
        buf.data() + sizeof(out_hdr) + out_hdr.payload_len,
        buf.data() + sizeof(out_hdr) + out_hdr.payload_len +
            out_hdr.metadata_len);
    benchmark::DoNotOptimize(out_hdr);
    benchmark::DoNotOptimize(out_payload.data());
    benchmark::DoNotOptimize(out_meta.data());
  }
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

// ── Registration ─────────────────────────────────────────────────────

BENCHMARK(BM_Memcpy_Serialize_Tiny);
BENCHMARK(BM_Memcpy_Serialize_Medium);
BENCHMARK(BM_Memcpy_Serialize_Complex);
BENCHMARK(BM_Memcpy_Deserialize_Tiny);
BENCHMARK(BM_Memcpy_Deserialize_Medium);
BENCHMARK(BM_Memcpy_Deserialize_Complex);

BENCHMARK_MAIN();
