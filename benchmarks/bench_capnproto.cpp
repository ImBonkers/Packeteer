#include "benchmark.capnp.h"
#include "common.hpp"
#include <benchmark/benchmark.h>

#include <capnp/message.h>
#include <capnp/serialize.h>
#include <kj/array.h>

// ── Serialize benchmarks ─────────────────────────────────────────────

static void BM_CapnProto_Serialize_Tiny(benchmark::State &state) {
  bench::TinyData d;
  kj::Array<capnp::word> wire;
  for (auto _ : state) {
    capnp::MallocMessageBuilder message;
    auto msg = message.initRoot<TinyMessage>();
    msg.setMsgType(d.msg_type);
    msg.setSenderId(d.sender_id);
    msg.setSequence(d.sequence);
    msg.setFlags(d.flags);
    wire = capnp::messageToFlatArray(message);
    benchmark::DoNotOptimize(wire.begin());
  }
  state.counters["size"] = static_cast<double>(wire.asBytes().size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(wire.asBytes().size()));
}

static void BM_CapnProto_Serialize_Medium(benchmark::State &state) {
  bench::MediumData d;
  kj::Array<capnp::word> wire;
  for (auto _ : state) {
    capnp::MallocMessageBuilder message;
    auto msg = message.initRoot<MediumMessage>();
    msg.setMsgType(d.msg_type);
    msg.setSenderId(d.sender_id);
    msg.setTimestamp(d.timestamp);
    msg.setPosX(d.pos_x);
    msg.setPosY(d.pos_y);
    msg.setPosZ(d.pos_z);
    msg.setHeading(d.heading);
    msg.setStatus(d.status);
    msg.setSessionId(d.session_id);
    wire = capnp::messageToFlatArray(message);
    benchmark::DoNotOptimize(wire.begin());
  }
  state.counters["size"] = static_cast<double>(wire.asBytes().size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(wire.asBytes().size()));
}

static void BM_CapnProto_Serialize_Complex(benchmark::State &state) {
  bench::ComplexData d;
  const auto &payload = bench::complex_payload();
  const auto &metadata = bench::complex_metadata();
  kj::Array<capnp::word> wire;
  for (auto _ : state) {
    capnp::MallocMessageBuilder message;
    auto msg = message.initRoot<ComplexMessage>();
    msg.setMsgType(d.msg_type);
    msg.setSenderId(d.sender_id);
    msg.setTimestamp(d.timestamp);
    msg.setPriority(d.priority);
    msg.setPayload(payload.c_str());
    msg.setMetadata(kj::arrayPtr(metadata.data(), metadata.size()));
    wire = capnp::messageToFlatArray(message);
    benchmark::DoNotOptimize(wire.begin());
  }
  state.counters["size"] = static_cast<double>(wire.asBytes().size());
  state.SetBytesProcessed(state.iterations() *
                          static_cast<int64_t>(wire.asBytes().size()));
}

// ── Deserialize benchmarks ───────────────────────────────────────────

static void BM_CapnProto_Deserialize_Tiny(benchmark::State &state) {
  bench::TinyData d;
  capnp::MallocMessageBuilder builder;
  auto msg = builder.initRoot<TinyMessage>();
  msg.setMsgType(d.msg_type);
  msg.setSenderId(d.sender_id);
  msg.setSequence(d.sequence);
  msg.setFlags(d.flags);
  auto wire = capnp::messageToFlatArray(builder);
  auto sz = wire.asBytes().size();
  for (auto _ : state) {
    auto reader = capnp::FlatArrayMessageReader(wire.asPtr());
    auto r = reader.getRoot<TinyMessage>();
    benchmark::DoNotOptimize(r.getMsgType());
    benchmark::DoNotOptimize(r.getSenderId());
    benchmark::DoNotOptimize(r.getSequence());
    benchmark::DoNotOptimize(r.getFlags());
  }
  state.SetBytesProcessed(state.iterations() * static_cast<int64_t>(sz));
}

static void BM_CapnProto_Deserialize_Medium(benchmark::State &state) {
  bench::MediumData d;
  capnp::MallocMessageBuilder builder;
  auto msg = builder.initRoot<MediumMessage>();
  msg.setMsgType(d.msg_type);
  msg.setSenderId(d.sender_id);
  msg.setTimestamp(d.timestamp);
  msg.setPosX(d.pos_x);
  msg.setPosY(d.pos_y);
  msg.setPosZ(d.pos_z);
  msg.setHeading(d.heading);
  msg.setStatus(d.status);
  msg.setSessionId(d.session_id);
  auto wire = capnp::messageToFlatArray(builder);
  auto sz = wire.asBytes().size();
  for (auto _ : state) {
    auto reader = capnp::FlatArrayMessageReader(wire.asPtr());
    auto r = reader.getRoot<MediumMessage>();
    benchmark::DoNotOptimize(r.getMsgType());
    benchmark::DoNotOptimize(r.getSenderId());
    benchmark::DoNotOptimize(r.getTimestamp());
    benchmark::DoNotOptimize(r.getPosX());
    benchmark::DoNotOptimize(r.getPosY());
    benchmark::DoNotOptimize(r.getPosZ());
    benchmark::DoNotOptimize(r.getHeading());
    benchmark::DoNotOptimize(r.getStatus());
    benchmark::DoNotOptimize(r.getSessionId());
  }
  state.SetBytesProcessed(state.iterations() * static_cast<int64_t>(sz));
}

static void BM_CapnProto_Deserialize_Complex(benchmark::State &state) {
  bench::ComplexData d;
  const auto &payload = bench::complex_payload();
  const auto &metadata = bench::complex_metadata();
  capnp::MallocMessageBuilder builder;
  auto msg = builder.initRoot<ComplexMessage>();
  msg.setMsgType(d.msg_type);
  msg.setSenderId(d.sender_id);
  msg.setTimestamp(d.timestamp);
  msg.setPriority(d.priority);
  msg.setPayload(payload.c_str());
  msg.setMetadata(kj::arrayPtr(metadata.data(), metadata.size()));
  auto wire = capnp::messageToFlatArray(builder);
  auto sz = wire.asBytes().size();
  for (auto _ : state) {
    auto reader = capnp::FlatArrayMessageReader(wire.asPtr());
    auto r = reader.getRoot<ComplexMessage>();
    benchmark::DoNotOptimize(r.getMsgType());
    benchmark::DoNotOptimize(r.getSenderId());
    benchmark::DoNotOptimize(r.getTimestamp());
    benchmark::DoNotOptimize(r.getPriority());
    benchmark::DoNotOptimize(r.getPayload().cStr());
    benchmark::DoNotOptimize(r.getMetadata().begin());
  }
  state.SetBytesProcessed(state.iterations() * static_cast<int64_t>(sz));
}

// ── Registration ─────────────────────────────────────────────────────

BENCHMARK(BM_CapnProto_Serialize_Tiny);
BENCHMARK(BM_CapnProto_Serialize_Medium);
BENCHMARK(BM_CapnProto_Serialize_Complex);
BENCHMARK(BM_CapnProto_Deserialize_Tiny);
BENCHMARK(BM_CapnProto_Deserialize_Medium);
BENCHMARK(BM_CapnProto_Deserialize_Complex);

BENCHMARK_MAIN();
