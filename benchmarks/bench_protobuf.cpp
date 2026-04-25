#include "benchmark.pb.h"
#include "common.hpp"
#include <benchmark/benchmark.h>
#include <string>

// ── Helpers ──────────────────────────────────────────────────────────

static void fill_tiny(bench::TinyMessage &msg) {
  bench::TinyData d;
  msg.set_msg_type(d.msg_type);
  msg.set_sender_id(d.sender_id);
  msg.set_sequence(d.sequence);
  msg.set_flags(d.flags);
}

static void fill_medium(bench::MediumMessage &msg) {
  bench::MediumData d;
  msg.set_msg_type(d.msg_type);
  msg.set_sender_id(d.sender_id);
  msg.set_timestamp(d.timestamp);
  msg.set_pos_x(d.pos_x);
  msg.set_pos_y(d.pos_y);
  msg.set_pos_z(d.pos_z);
  msg.set_heading(d.heading);
  msg.set_status(d.status);
  msg.set_session_id(d.session_id);
}

static void fill_complex(bench::ComplexMessage &msg) {
  bench::ComplexData d;
  msg.set_msg_type(d.msg_type);
  msg.set_sender_id(d.sender_id);
  msg.set_timestamp(d.timestamp);
  msg.set_priority(d.priority);
  msg.set_payload(bench::complex_payload());
  msg.set_metadata(bench::complex_metadata().data(),
                   bench::complex_metadata().size());
}

// ── Serialize benchmarks ─────────────────────────────────────────────

static void BM_Protobuf_Serialize_Tiny(benchmark::State &state) {
  bench::TinyMessage msg;
  fill_tiny(msg);
  std::string out;
  for (auto _ : state) {
    out.clear();
    msg.SerializeToString(&out);
    benchmark::DoNotOptimize(out.data());
  }
  state.counters["size"] = static_cast<double>(out.size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(out.size()));
}

static void BM_Protobuf_Serialize_Medium(benchmark::State &state) {
  bench::MediumMessage msg;
  fill_medium(msg);
  std::string out;
  for (auto _ : state) {
    out.clear();
    msg.SerializeToString(&out);
    benchmark::DoNotOptimize(out.data());
  }
  state.counters["size"] = static_cast<double>(out.size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(out.size()));
}

static void BM_Protobuf_Serialize_Complex(benchmark::State &state) {
  bench::ComplexMessage msg;
  fill_complex(msg);
  std::string out;
  for (auto _ : state) {
    out.clear();
    msg.SerializeToString(&out);
    benchmark::DoNotOptimize(out.data());
  }
  state.counters["size"] = static_cast<double>(out.size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(out.size()));
}

// ── Deserialize benchmarks ───────────────────────────────────────────

static void BM_Protobuf_Deserialize_Tiny(benchmark::State &state) {
  bench::TinyMessage msg;
  fill_tiny(msg);
  std::string wire;
  msg.SerializeToString(&wire);
  for (auto _ : state) {
    bench::TinyMessage out;
    out.ParseFromString(wire);
    benchmark::DoNotOptimize(&out);
  }
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(wire.size()));
}

static void BM_Protobuf_Deserialize_Medium(benchmark::State &state) {
  bench::MediumMessage msg;
  fill_medium(msg);
  std::string wire;
  msg.SerializeToString(&wire);
  for (auto _ : state) {
    bench::MediumMessage out;
    out.ParseFromString(wire);
    benchmark::DoNotOptimize(&out);
  }
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(wire.size()));
}

static void BM_Protobuf_Deserialize_Complex(benchmark::State &state) {
  bench::ComplexMessage msg;
  fill_complex(msg);
  std::string wire;
  msg.SerializeToString(&wire);
  for (auto _ : state) {
    bench::ComplexMessage out;
    out.ParseFromString(wire);
    benchmark::DoNotOptimize(&out);
  }
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(wire.size()));
}

// ── Registration ─────────────────────────────────────────────────────

BENCHMARK(BM_Protobuf_Serialize_Tiny);
BENCHMARK(BM_Protobuf_Serialize_Medium);
BENCHMARK(BM_Protobuf_Serialize_Complex);
BENCHMARK(BM_Protobuf_Deserialize_Tiny);
BENCHMARK(BM_Protobuf_Deserialize_Medium);
BENCHMARK(BM_Protobuf_Deserialize_Complex);

BENCHMARK_MAIN();
