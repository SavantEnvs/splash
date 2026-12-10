#!/usr/bin/env bash
#
# mayhem/build.sh -- build splash's fuzz harnesses and the upstream tests test.sh runs.
#
# splash's own build (Makefile, dev/native.mk) is macOS/arm64 only (xcrun clang++, Metal). Its
# portable C++ (the GGUF header parser, the wire protocol, the engine/scheduler/cache control plane)
# builds on Linux unchanged; this script compiles exactly the source lists dev/native.mk gives the
# gguf-file, protocol and native-engine-loop tests, with -std=c++20 -Iruntime -Idev as upstream does.
# mayhem/shim/ supplies the handful of Darwin names those sources reach (mach/sysctl/dispatch types,
# CLOCK_UPTIME_RAW, st_mtimespec, F_NOCACHE); the shims report "unavailable", so the code takes its
# no-host-statistics paths. Upstream files are untouched.
#
# Outputs: /mayhem/fuzz_<t> (libFuzzer) and /mayhem/fuzz_<t>-standalone for each harness, and the
# upstream test binaries in build/mayhem/tests/ (normal flags), which test.sh runs.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
OUT=build/mayhem            # under upstream's gitignored build/
mkdir -p "$OUT/fuzz" "$OUT/tests"

COMMON="-std=c++20 -include mayhem/shim/darwin.h -Imayhem/shim -Iruntime -Idev -Idev/tests/engine -w"

# dev/native.mk: NATIVE_RUNTIME_SOURCES + MemoryGovernor/MemoryControl/MemoryLedger (native-engine-loop).
ENGINE_SOURCES="runtime/engine/Scheduler.cpp runtime/model/DraftContextPlan.cpp
  runtime/engine/KvPool.cpp runtime/engine/KvCache.cpp runtime/engine/StateCache.cpp runtime/engine/Cache.cpp
  runtime/engine/WriteBehind.cpp runtime/engine/Engine.cpp runtime/engine/EngineMemory.cpp
  runtime/engine/PassCommand.cpp runtime/engine/WeightResidency.cpp runtime/engine/Protocol.cpp
  runtime/engine/NativeRuntime.cpp runtime/engine/MemoryGovernor.cpp runtime/engine/MemoryControl.cpp
  runtime/engine/MemoryLedger.cpp dev/tests/engine/ProtocolPeer.cpp"
GGUF_SOURCES="runtime/model/GgufFile.cpp runtime/model/WeightSource.cpp"

obj() { echo "$1/$(echo "$2" | tr / _).o"; }

# compile <dir> <flags> <sources...>: one object per source, in parallel.
compile() {
  local dir="$1" flags="$2"; shift 2
  printf '%s\n' "$@" | xargs -P "$MAYHEM_JOBS" -I{} sh -c \
    'o="$1/$(echo "$3" | tr / _).o"; exec $4 $2 -c "$3" -o "$o"' _ "$dir" "$flags" {} "$CXX"
}

# 1) The project and the harnesses, sanitized and coverage-instrumented, DWARF 3.
FUZZ_FLAGS="$COMMON -O1 $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link"
compile "$OUT/fuzz" "$FUZZ_FLAGS" $ENGINE_SOURCES $GGUF_SOURCES \
  mayhem/harnesses/fuzz_gguf_file.cpp mayhem/harnesses/fuzz_protocol_frames.cpp \
  mayhem/harnesses/fuzz_native_runtime.cpp mayhem/harnesses/fuzz_gguf_plan.cpp runtime/model/GgufImage.cpp
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$OUT/fuzz/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/fuzz/standalone_main.o"

link() { # link <name> <sources...>
  local name="$1"; shift
  local objs=""
  for s in "$@"; do objs="$objs $(obj "$OUT/fuzz" "$s")"; done
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE $objs "$OUT/fuzz/lsan_off.o" -lpthread -o "/mayhem/$name"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $objs "$OUT/fuzz/lsan_off.o" "$OUT/fuzz/standalone_main.o" -lpthread \
    -o "/mayhem/$name-standalone"
}
link fuzz_gguf_file mayhem/harnesses/fuzz_gguf_file.cpp $GGUF_SOURCES
link fuzz_protocol_frames mayhem/harnesses/fuzz_protocol_frames.cpp runtime/engine/Protocol.cpp
link fuzz_gguf_plan mayhem/harnesses/fuzz_gguf_plan.cpp runtime/model/GgufImage.cpp $GGUF_SOURCES
link fuzz_native_runtime mayhem/harnesses/fuzz_native_runtime.cpp $ENGINE_SOURCES

# 2) Upstream's own tests with normal flags (dev/native.mk source lists), for test.sh.
TEST_FLAGS="$COMMON -O1 $COVERAGE_FLAGS"
NL_TESTS="dev/tests/engine/native_loop_wire_test.cpp dev/tests/engine/native_loop_weights_test.cpp
  dev/tests/engine/native_loop_memory_test.cpp dev/tests/engine/native_loop_test_main.cpp"
compile "$OUT/tests" "$TEST_FLAGS" $ENGINE_SOURCES $GGUF_SOURCES $NL_TESTS \
  dev/tests/engine/protocol_test.cpp dev/tests/engine/gguf_file_test.cpp
tlink() { # tlink <name> <sources...>
  local name="$1"; shift
  local objs=""
  for s in "$@"; do objs="$objs $(obj "$OUT/tests" "$s")"; done
  $CXX $COVERAGE_FLAGS $objs -lpthread -o "$OUT/tests/$name"
}
tlink native-engine-loop $ENGINE_SOURCES $NL_TESTS
tlink protocol runtime/engine/Protocol.cpp dev/tests/engine/ProtocolPeer.cpp dev/tests/engine/protocol_test.cpp
tlink gguf-file $GGUF_SOURCES dev/tests/engine/gguf_file_test.cpp

ls -l /mayhem/fuzz_gguf_file /mayhem/fuzz_gguf_plan /mayhem/fuzz_protocol_frames /mayhem/fuzz_native_runtime "$OUT"/tests/
