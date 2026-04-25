#!/usr/bin/env python3
"""
Run all available Packeteer benchmarks and produce a comparison table.

Usage:
    python3 benchmarks/run_benchmarks.py [build_dir]

Defaults to ./build/benchmarks.  Each bench_* binary is run with
--benchmark_format=json and results are merged into a single table.
"""

import json
import os
import subprocess
import sys
from pathlib import Path

# ── Configuration ─────────────────────────────────────────────────────

REPETITIONS = 5          # statistical repetitions per benchmark
BUILD_DIR   = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/benchmarks")

BENCHMARKS = [
    "bench_packeteer",
    "bench_memcpy",
    "bench_protobuf",
    "bench_flatbuffers",
    "bench_capnproto",
    "bench_msgpack",
]

# ── Run each benchmark ────────────────────────────────────────────────

results = {}  # name -> {time_ns, bytes_per_sec, size}

for bench in BENCHMARKS:
    exe = BUILD_DIR / bench
    if not exe.exists():
        print(f"  skip {bench} (not built)")
        continue

    print(f"  run  {bench} ...")
    try:
        proc = subprocess.run(
            [str(exe),
             f"--benchmark_repetitions={REPETITIONS}",
             "--benchmark_format=json",
             "--benchmark_report_aggregates_only=true"],
            capture_output=True, text=True, timeout=300,
        )
    except subprocess.TimeoutExpired:
        print(f"  TIMEOUT {bench}")
        continue

    if proc.returncode != 0:
        print(f"  FAIL {bench}: {proc.stderr[:200]}")
        continue

    data = json.loads(proc.stdout)
    for bm in data.get("benchmarks", []):
        name = bm["name"]
        if "_mean" not in name:
            continue
        clean = name.replace("_mean", "")
        results[clean] = {
            "time_ns":       bm.get("real_time", 0),
            "cpu_ns":        bm.get("cpu_time", 0),
            "bytes_per_sec": bm.get("bytes_per_second", 0),
            "size":          bm.get("size", 0),
        }

# ── Build comparison table ────────────────────────────────────────────

if not results:
    print("\nNo results collected. Did you build the benchmarks?")
    print("  cmake -B build -DPACKETEER_BENCHMARKS=ON && cmake --build build")
    sys.exit(1)

# Group by packet size
sizes = ["Tiny", "Medium", "Complex"]
ops   = ["Serialize", "Deserialize"]

# Collect all libraries
libs = sorted({k.split("_")[1] for k in results})

def get(lib, op, size):
    key = f"BM_{lib}_{op}_{size}"
    return results.get(key)

# Print header
print()
print("=" * 90)
print("PACKETEER BENCHMARK RESULTS")
print("=" * 90)
print(f"{'':30s} {'Time (ns)':>12s} {'Throughput':>14s} {'Size (B)':>10s}")
print("-" * 90)

for size in sizes:
    print(f"\n{'── ' + size + ' packet ':─<90s}")
    for op in ops:
        for lib in libs:
            r = get(lib, op, size)
            if r is None:
                continue
            label = f"  {lib:12s} {op:14s}"

            time_str = f"{r['time_ns']:.1f}"

            bps = r["bytes_per_sec"]
            if bps > 1e9:
                tp_str = f"{bps/1e9:.2f} GB/s"
            elif bps > 1e6:
                tp_str = f"{bps/1e6:.2f} MB/s"
            else:
                tp_str = f"{bps:.0f} B/s"

            sz = r["size"]
            sz_str = f"{sz:.0f}" if sz else "-"

            print(f"{label:30s} {time_str:>12s} {tp_str:>14s} {sz_str:>10s}")

print()
print("=" * 90)
print("Notes:")
print("  - Time is wall-clock mean over", REPETITIONS, "repetitions")
print("  - Throughput = bytes_processed / real_time")
print("  - Size = serialized output bytes (reported for serialize only)")
print("  - Lower time is better, higher throughput is better, lower size is better")
print("  - Memcpy is the theoretical floor (no endian swap, no framing, no validation)")
print("=" * 90)
