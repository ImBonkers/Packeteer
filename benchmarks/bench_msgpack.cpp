#include "common.hpp"
#include <benchmark/benchmark.h>
#include <msgpack.hpp>

// ── msgpack-adaptable structs ────────────────────────────────────────

struct MsgTiny {
  uint8_t msg_type;
  uint16_t sender_id;
  uint32_t sequence;
  uint8_t flags;
  MSGPACK_DEFINE(msg_type, sender_id, sequence, flags);
};

struct MsgMedium {
  uint8_t msg_type;
  uint16_t sender_id;
  uint32_t timestamp;
  float pos_x;
  float pos_y;
  float pos_z;
  uint16_t heading;
  uint8_t status;
  uint32_t session_id;
  MSGPACK_DEFINE(msg_type, sender_id, timestamp, pos_x, pos_y, pos_z, heading,
                 status, session_id);
};

struct MsgComplex {
  uint8_t msg_type;
  uint16_t sender_id;
  uint32_t timestamp;
  uint8_t priority;
  std::string payload;
  std::vector<uint8_t> metadata;
  MSGPACK_DEFINE(msg_type, sender_id, timestamp, priority, payload, metadata);
};

// ── Helpers ──────────────────────────────────────────────────────────

static MsgTiny make_tiny() {
  bench::TinyData d;
  return {d.msg_type, d.sender_id, d.sequence, d.flags};
}
static MsgMedium make_medium() {
  bench::MediumData d;
  return {d.msg_type, d.sender_id, d.timestamp, d.pos_x,     d.pos_y,
          d.pos_z,    d.heading,   d.status,    d.session_id};
}
static MsgComplex make_complex() {
  bench::ComplexData d;
  return {d.msg_type,
          d.sender_id,
          d.timestamp,
          d.priority,
          bench::complex_payload(),
          bench::complex_metadata()};
}

// ── Serialize benchmarks ─────────────────────────────────────────────

static void BM_MsgPack_Serialize_Tiny(benchmark::State &state) {
  auto msg = make_tiny();
  msgpack::sbuffer buf;
  for (auto _ : state) {
    buf.clear();
    msgpack::pack(buf, msg);
    benchmark::DoNotOptimize(buf.data());
  }
  state.counters["size"] = static_cast<double>(buf.size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

static void BM_MsgPack_Serialize_Medium(benchmark::State &state) {
  auto msg = make_medium();
  msgpack::sbuffer buf;
  for (auto _ : state) {
    buf.clear();
    msgpack::pack(buf, msg);
    benchmark::DoNotOptimize(buf.data());
  }
  state.counters["size"] = static_cast<double>(buf.size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

static void BM_MsgPack_Serialize_Complex(benchmark::State &state) {
  auto msg = make_complex();
  msgpack::sbuffer buf;
  for (auto _ : state) {
    buf.clear();
    msgpack::pack(buf, msg);
    benchmark::DoNotOptimize(buf.data());
  }
  state.counters["size"] = static_cast<double>(buf.size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

// ── Deserialize benchmarks ───────────────────────────────────────────

static void BM_MsgPack_Deserialize_Tiny(benchmark::State &state) {
  auto msg = make_tiny();
  msgpack::sbuffer buf;
  msgpack::pack(buf, msg);
  for (auto _ : state) {
    auto handle = msgpack::unpack(buf.data(), buf.size());
    MsgTiny out;
    handle.get().convert(out);
    benchmark::DoNotOptimize(out);
  }
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

static void BM_MsgPack_Deserialize_Medium(benchmark::State &state) {
  auto msg = make_medium();
  msgpack::sbuffer buf;
  msgpack::pack(buf, msg);
  for (auto _ : state) {
    auto handle = msgpack::unpack(buf.data(), buf.size());
    MsgMedium out;
    handle.get().convert(out);
    benchmark::DoNotOptimize(out);
  }
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

static void BM_MsgPack_Deserialize_Complex(benchmark::State &state) {
  auto msg = make_complex();
  msgpack::sbuffer buf;
  msgpack::pack(buf, msg);
  for (auto _ : state) {
    auto handle = msgpack::unpack(buf.data(), buf.size());
    MsgComplex out;
    handle.get().convert(out);
    benchmark::DoNotOptimize(out);
  }
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

// ── Registration ─────────────────────────────────────────────────────

BENCHMARK(BM_MsgPack_Serialize_Tiny);
BENCHMARK(BM_MsgPack_Serialize_Medium);
BENCHMARK(BM_MsgPack_Serialize_Complex);
BENCHMARK(BM_MsgPack_Deserialize_Tiny);
BENCHMARK(BM_MsgPack_Deserialize_Medium);
BENCHMARK(BM_MsgPack_Deserialize_Complex);

BENCHMARK_MAIN();
