# ── Packeteer Benchmark Suite ─────────────────────────────────────────
#
# Compares Packeteer against:
#   - Raw memcpy          (always built — theoretical floor)
#   - Protocol Buffers    (optional — requires system libprotobuf-dev)
#   - FlatBuffers         (optional — fetched via FetchContent)
#   - Cap'n Proto         (optional — requires system libcapnp-dev)
#   - MessagePack         (optional — fetched via FetchContent)
#
# Usage:
#   cmake -B build -DPACKETEER_BENCHMARKS=ON
#   cmake --build build --target bench_packeteer bench_memcpy ...
#   ./build/benchmarks/bench_packeteer --benchmark_format=json
#
# All benchmark binaries accept standard Google Benchmark flags:
#   --benchmark_repetitions=5   (statistical significance)
#   --benchmark_format=json     (machine-readable output)
#   --benchmark_out=file.json   (write to file)

cmake_minimum_required(VERSION 3.20)

include(FetchContent)

# ── Compiler flags: -O2 across all benchmarks for fairness ────────────
# No LTO, no march=native — purely portable comparison.
set(BENCH_CXX_FLAGS -O2)

# ── Google Benchmark (always required) ────────────────────────────────

FetchContent_Declare(
    benchmark
    GIT_REPOSITORY https://github.com/google/benchmark.git
    GIT_TAG        v1.9.1
    GIT_SHALLOW    TRUE
)
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(benchmark)

# ── Helper: add a benchmark target with consistent flags ──────────────

function(add_bench NAME)
    cmake_parse_arguments(BENCH "" "" "SOURCES;LIBS;INCLUDES" ${ARGN})
    add_executable(${NAME} ${BENCH_SOURCES})
    target_compile_features(${NAME} PRIVATE cxx_std_20)
    target_compile_options(${NAME} PRIVATE ${BENCH_CXX_FLAGS})
    target_include_directories(${NAME} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PROJECT_SOURCE_DIR}/include
    )
    if(BENCH_INCLUDES)
        target_include_directories(${NAME} PRIVATE ${BENCH_INCLUDES})
    endif()
    target_link_libraries(${NAME} PRIVATE benchmark::benchmark ${BENCH_LIBS})
endfunction()

# ── 1. Packeteer (always built) ───────────────────────────────────────

add_bench(bench_packeteer SOURCES bench_packeteer.cpp)

# ── 2. Raw memcpy baseline (always built) ─────────────────────────────

add_bench(bench_memcpy SOURCES bench_memcpy.cpp)

# ── 3. Protocol Buffers (optional — system install) ───────────────────

option(BENCH_PROTOBUF "Build Protocol Buffers benchmark (requires libprotobuf-dev)" ON)
if(BENCH_PROTOBUF)
    find_package(Protobuf QUIET)
    if(Protobuf_FOUND)
        message(STATUS "Protobuf found — building bench_protobuf")
        protobuf_generate_cpp(PROTO_SRCS PROTO_HDRS
            ${CMAKE_CURRENT_SOURCE_DIR}/schemas/benchmark.proto)
        add_bench(bench_protobuf
            SOURCES bench_protobuf.cpp ${PROTO_SRCS}
            LIBS    protobuf::libprotobuf
            INCLUDES ${CMAKE_CURRENT_BINARY_DIR}   # for generated .pb.h
        )
    else()
        message(STATUS "Protobuf NOT found — skipping bench_protobuf"
                       " (install: apt install libprotobuf-dev protobuf-compiler)")
    endif()
endif()

# ── 4. FlatBuffers (optional — fetched) ───────────────────────────────

option(BENCH_FLATBUFFERS "Build FlatBuffers benchmark" ON)
if(BENCH_FLATBUFFERS)
    FetchContent_Declare(
        flatbuffers
        GIT_REPOSITORY https://github.com/google/flatbuffers.git
        GIT_TAG        v24.3.25
        GIT_SHALLOW    TRUE
    )
    set(FLATBUFFERS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(flatbuffers)

    # Generate C++ header from .fbs schema
    set(FBS_SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/schemas/benchmark.fbs)
    set(FBS_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/benchmark_generated.h)
    add_custom_command(
        OUTPUT  ${FBS_GENERATED}
        COMMAND flatc --cpp -o ${CMAKE_CURRENT_BINARY_DIR} ${FBS_SCHEMA}
        DEPENDS ${FBS_SCHEMA} flatc
        COMMENT "Generating FlatBuffers header"
    )

    add_bench(bench_flatbuffers
        SOURCES  bench_flatbuffers.cpp ${FBS_GENERATED}
        LIBS     flatbuffers
        INCLUDES ${CMAKE_CURRENT_BINARY_DIR}    # for benchmark_generated.h
                 ${flatbuffers_SOURCE_DIR}/include
    )

    message(STATUS "FlatBuffers — building bench_flatbuffers")
endif()

# ── 5. Cap'n Proto (optional — system install) ────────────────────────

option(BENCH_CAPNPROTO "Build Cap'n Proto benchmark (requires libcapnp-dev)" ON)
if(BENCH_CAPNPROTO)
    find_package(CapnProto QUIET)
    if(CapnProto_FOUND)
        message(STATUS "Cap'n Proto found — building bench_capnproto")
        capnp_generate_cpp(CAPNP_SRCS CAPNP_HDRS
            ${CMAKE_CURRENT_SOURCE_DIR}/schemas/benchmark.capnp)
        add_bench(bench_capnproto
            SOURCES  bench_capnproto.cpp ${CAPNP_SRCS}
            LIBS     CapnProto::capnp
            INCLUDES ${CMAKE_CURRENT_BINARY_DIR}  # for generated .capnp.h
        )
    else()
        message(STATUS "Cap'n Proto NOT found — skipping bench_capnproto"
                       " (install: apt install libcapnp-dev capnproto)")
    endif()
endif()

# ── 6. MessagePack (optional — fetched, header-only) ─────────────────

option(BENCH_MSGPACK "Build MessagePack benchmark" ON)
if(BENCH_MSGPACK)
    FetchContent_Declare(
        msgpack-cxx
        GIT_REPOSITORY https://github.com/msgpack/msgpack-c.git
        GIT_TAG        cpp-6.1.1
        GIT_SHALLOW    TRUE
    )
    set(MSGPACK_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(MSGPACK_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(msgpack-cxx)

    add_bench(bench_msgpack
        SOURCES bench_msgpack.cpp
        LIBS    msgpack-cxx
    )

    message(STATUS "MessagePack — building bench_msgpack")
endif()
