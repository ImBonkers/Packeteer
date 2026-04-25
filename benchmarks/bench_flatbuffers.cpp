#include "benchmark_generated.h"
#include "common.hpp"
#include <benchmark/benchmark.h>
#include <flatbuffers/flatbuffers.h>

// ── Serialize benchmarks ─────────────────────────────────────────────

static void BM_FlatBuffers_Serialize_Tiny(benchmark::State &state) {
  bench::TinyData d;
  flatbuffers::FlatBufferBuilder builder(64);
  for (auto _ : state) {
    builder.Clear();
    auto offset = bench::fbs::CreateTinyMessage(
        builder, d.msg_type, d.sender_id, d.sequence, d.flags);
    builder.Finish(offset);
    benchmark::DoNotOptimize(builder.GetBufferPointer());
  }
  state.counters["size"] = static_cast<double>(builder.GetSize());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(builder.GetSize()));
}

static void BM_FlatBuffers_Serialize_Medium(benchmark::State &state) {
  bench::MediumData d;
  flatbuffers::FlatBufferBuilder builder(128);
  for (auto _ : state) {
    builder.Clear();
    auto offset = bench::fbs::CreateMediumMessage(
        builder, d.msg_type, d.sender_id, d.timestamp, d.pos_x, d.pos_y,
        d.pos_z, d.heading, d.status, d.session_id);
    builder.Finish(offset);
    benchmark::DoNotOptimize(builder.GetBufferPointer());
  }
  state.counters["size"] = static_cast<double>(builder.GetSize());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(builder.GetSize()));
}

static void BM_FlatBuffers_Serialize_Complex(benchmark::State &state) {
  bench::ComplexData d;
  const auto &payload = bench::complex_payload();
  const auto &metadata = bench::complex_metadata();
  flatbuffers::FlatBufferBuilder builder(512);
  for (auto _ : state) {
    builder.Clear();
    auto payload_off = builder.CreateString(payload);
    auto metadata_off = builder.CreateVector(metadata);
    auto offset = bench::fbs::CreateComplexMessage(
        builder, d.msg_type, d.sender_id, d.timestamp, d.priority, payload_off,
        metadata_off);
    builder.Finish(offset);
    benchmark::DoNotOptimize(builder.GetBufferPointer());
  }
  state.counters["size"] = static_cast<double>(builder.GetSize());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(builder.GetSize()));
}

// ── Deserialize benchmarks ───────────────────────────────────────────
// FlatBuffers is zero-copy: "deserialization" is just a pointer cast.
// We still access all fields to ensure a fair comparison.

static void BM_FlatBuffers_Deserialize_Tiny(benchmark::State &state) {
  bench::TinyData d;
  flatbuffers::FlatBufferBuilder builder(64);
  auto offset = bench::fbs::CreateTinyMessage(builder, d.msg_type, d.sender_id,
                                              d.sequence, d.flags);
  builder.Finish(offset);
  auto buf = builder.GetBufferPointer();
  auto sz = builder.GetSize();
  for (auto _ : state) {
    auto msg = bench::fbs::GetTinyMessage(buf);
    auto v1 = msg->msg_type();
    auto v2 = msg->sender_id();
    auto v3 = msg->sequence();
    auto v4 = msg->flags();
    benchmark::DoNotOptimize(v1);
    benchmark::DoNotOptimize(v2);
    benchmark::DoNotOptimize(v3);
    benchmark::DoNotOptimize(v4);
  }
  state.SetBytesProcessed(state.iterations() * static_cast<int64_t>(sz));
}

static void BM_FlatBuffers_Deserialize_Medium(benchmark::State &state) {
  bench::MediumData d;
  flatbuffers::FlatBufferBuilder builder(128);
  auto offset = bench::fbs::CreateMediumMessage(
      builder, d.msg_type, d.sender_id, d.timestamp, d.pos_x, d.pos_y, d.pos_z,
      d.heading, d.status, d.session_id);
  builder.Finish(offset);
  auto buf = builder.GetBufferPointer();
  auto sz = builder.GetSize();
  for (auto _ : state) {
    auto msg = flatbuffers::GetRoot<bench::fbs::MediumMessage>(buf);
    benchmark::DoNotOptimize(msg->msg_type());
    benchmark::DoNotOptimize(msg->sender_id());
    benchmark::DoNotOptimize(msg->timestamp());
    benchmark::DoNotOptimize(msg->pos_x());
    benchmark::DoNotOptimize(msg->pos_y());
    benchmark::DoNotOptimize(msg->pos_z());
    benchmark::DoNotOptimize(msg->heading());
    benchmark::DoNotOptimize(msg->status());
    benchmark::DoNotOptimize(msg->session_id());
  }
  state.SetBytesProcessed(state.iterations() * static_cast<int64_t>(sz));
}

static void BM_FlatBuffers_Deserialize_Complex(benchmark::State &state) {
  bench::ComplexData d;
  const auto &payload = bench::complex_payload();
  const auto &metadata = bench::complex_metadata();
  flatbuffers::FlatBufferBuilder builder(512);
  auto payload_off = builder.CreateString(payload);
  auto metadata_off = builder.CreateVector(metadata);
  auto offset = bench::fbs::CreateComplexMessage(
      builder, d.msg_type, d.sender_id, d.timestamp, d.priority, payload_off,
      metadata_off);
  builder.Finish(offset);
  auto buf = builder.GetBufferPointer();
  auto sz = builder.GetSize();
  for (auto _ : state) {
    auto msg = flatbuffers::GetRoot<bench::fbs::ComplexMessage>(buf);
    benchmark::DoNotOptimize(msg->msg_type());
    benchmark::DoNotOptimize(msg->sender_id());
    benchmark::DoNotOptimize(msg->timestamp());
    benchmark::DoNotOptimize(msg->priority());
    benchmark::DoNotOptimize(msg->payload()->data());
    benchmark::DoNotOptimize(msg->metadata()->data());
  }
  state.SetBytesProcessed(state.iterations() * static_cast<int64_t>(sz));
}

// ── Registration ─────────────────────────────────────────────────────

BENCHMARK(BM_FlatBuffers_Serialize_Tiny);
BENCHMARK(BM_FlatBuffers_Serialize_Medium);
BENCHMARK(BM_FlatBuffers_Serialize_Complex);
BENCHMARK(BM_FlatBuffers_Deserialize_Tiny);
BENCHMARK(BM_FlatBuffers_Deserialize_Medium);
BENCHMARK(BM_FlatBuffers_Deserialize_Complex);

BENCHMARK_MAIN();
