#include "common.hpp"
#include <benchmark/benchmark.h>
#include <packeteer.hpp>

using namespace packeteer;

// ── Packet definitions ───────────────────────────────────────────────

using TinyPacket =
    Packet<BigEndian, Field<uint8_t, "msg_type">, Field<uint16_t, "sender_id">,
           Field<uint32_t, "sequence">, Field<uint8_t, "flags">>;

using MediumPacket =
    Packet<BigEndian, Field<uint8_t, "msg_type">, Field<uint16_t, "sender_id">,
           Field<uint32_t, "timestamp">, Field<float, "pos_x">,
           Field<float, "pos_y">, Field<float, "pos_z">,
           Field<uint16_t, "heading">, Field<uint8_t, "status">,
           Field<uint32_t, "session_id">>;

using ComplexPacket =
    Packet<BigEndian, Field<uint8_t, "msg_type">, Field<uint16_t, "sender_id">,
           Field<uint32_t, "timestamp">, Field<uint8_t, "priority">,
           Length<uint16_t, "payload">, StringField<"payload">,
           Length<uint16_t, "metadata">, VarField<uint8_t, "metadata">>;

// ── Helpers ──────────────────────────────────────────────────────────

static TinyPacket make_tiny() {
  TinyPacket p;
  bench::TinyData d;
  p.get<"msg_type">() = d.msg_type;
  p.get<"sender_id">() = d.sender_id;
  p.get<"sequence">() = d.sequence;
  p.get<"flags">() = d.flags;
  return p;
}

static MediumPacket make_medium() {
  MediumPacket p;
  bench::MediumData d;
  p.get<"msg_type">() = d.msg_type;
  p.get<"sender_id">() = d.sender_id;
  p.get<"timestamp">() = d.timestamp;
  p.get<"pos_x">() = d.pos_x;
  p.get<"pos_y">() = d.pos_y;
  p.get<"pos_z">() = d.pos_z;
  p.get<"heading">() = d.heading;
  p.get<"status">() = d.status;
  p.get<"session_id">() = d.session_id;
  return p;
}

static ComplexPacket make_complex() {
  ComplexPacket p;
  bench::ComplexData d;
  p.get<"msg_type">() = d.msg_type;
  p.get<"sender_id">() = d.sender_id;
  p.get<"timestamp">() = d.timestamp;
  p.get<"priority">() = d.priority;
  p.get<"payload">().set(bench::complex_payload());
  p.get<"metadata">() = bench::complex_metadata();
  return p;
}

// ── Serialize benchmarks ─────────────────────────────────────────────

static void BM_Packeteer_Serialize_Tiny(benchmark::State &state) {
  auto pkt = make_tiny();
  std::vector<uint8_t> buf;
  buf.reserve(64);
  for (auto _ : state) {
    buf.clear();
    bool ok = serialize(pkt, buf);
    benchmark::DoNotOptimize(ok);
    benchmark::DoNotOptimize(buf.data());
  }
  state.counters["size"] = static_cast<double>(buf.size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

static void BM_Packeteer_Serialize_Medium(benchmark::State &state) {
  auto pkt = make_medium();
  std::vector<uint8_t> buf;
  buf.reserve(128);
  for (auto _ : state) {
    buf.clear();
    bool ok = serialize(pkt, buf);
    benchmark::DoNotOptimize(ok);
    benchmark::DoNotOptimize(buf.data());
  }
  state.counters["size"] = static_cast<double>(buf.size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

static void BM_Packeteer_Serialize_Complex(benchmark::State &state) {
  auto pkt = make_complex();
  std::vector<uint8_t> buf;
  buf.reserve(512);
  for (auto _ : state) {
    buf.clear();
    bool ok = serialize(pkt, buf);
    benchmark::DoNotOptimize(ok);
    benchmark::DoNotOptimize(buf.data());
  }
  state.counters["size"] = static_cast<double>(buf.size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

// ── Deserialize benchmarks ───────────────────────────────────────────

static void BM_Packeteer_Deserialize_Tiny(benchmark::State &state) {
  auto pkt = make_tiny();
  std::vector<uint8_t> buf;
  (void)serialize(pkt, buf);
  for (auto _ : state) {
    TinyPacket out;
    const uint8_t *ptr = buf.data();
    bool ok = deserialize(out, ptr, ptr + buf.size());
    benchmark::DoNotOptimize(ok);
    benchmark::DoNotOptimize(out);
  }
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

static void BM_Packeteer_Deserialize_Medium(benchmark::State &state) {
  auto pkt = make_medium();
  std::vector<uint8_t> buf;
  (void)serialize(pkt, buf);
  for (auto _ : state) {
    MediumPacket out;
    const uint8_t *ptr = buf.data();
    bool ok = deserialize(out, ptr, ptr + buf.size());
    benchmark::DoNotOptimize(ok);
    benchmark::DoNotOptimize(out);
  }
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

static void BM_Packeteer_Deserialize_Complex(benchmark::State &state) {
  auto pkt = make_complex();
  std::vector<uint8_t> buf;
  (void)serialize(pkt, buf);
  for (auto _ : state) {
    ComplexPacket out;
    const uint8_t *ptr = buf.data();
    bool ok = deserialize(out, ptr, ptr + buf.size());
    benchmark::DoNotOptimize(ok);
    benchmark::DoNotOptimize(out);
  }
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(buf.size()));
}

// ── Registration ─────────────────────────────────────────────────────

BENCHMARK(BM_Packeteer_Serialize_Tiny);
BENCHMARK(BM_Packeteer_Serialize_Medium);
BENCHMARK(BM_Packeteer_Serialize_Complex);
BENCHMARK(BM_Packeteer_Deserialize_Tiny);
BENCHMARK(BM_Packeteer_Deserialize_Medium);
BENCHMARK(BM_Packeteer_Deserialize_Complex);

BENCHMARK_MAIN();
