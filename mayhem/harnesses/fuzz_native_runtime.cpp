// Fuzzes splash's engine behind its wire protocol: bytes go to engine::NativeRuntime::receive exactly
// as the Python server writes them to the engine's pipe, and the loop is ticked as FdTransport ticks
// it. That drives FrameParser/decodeFrame, NativeRuntime, Engine, Scheduler, EngineMemory and the
// prefix cache (Cache, KvCache, KvPool, StateCache) over upstream's own fake model and KV storage
// (dev/tests/engine/LoopFixture.hpp, the fixture of the native-loop tests).
//
// Input layout:
//   byte 0           options: bit0 = a KV disk tier under the cache, bit1 = persistent tier,
//                    bit2 = announce Ready first (as main.mm does before serving)
//   then repeated:   u16le length, `length` bytes for one receive(), u8 tick count (low 4 bits)
//
// Crash conditions beyond ASan/UBSan: the engine reporting itself failed (NativeRuntime turns an
// engine exception, e.g. a std::logic_error from a broken cache invariant, into an ErrorEvent and
// stops) and Cache::checkInvariants failing between commands -- both are the engine's defects, never
// the client's (client mistakes are protocol issues that close the connection or fail one request).
#include "LoopFixture.hpp"
#include "ProtocolPeer.hpp"
// Upstream's GPU-free MetalBackend stand-in (defines its members; one TU of a test that links no
// Metal backend includes it, as native_loop_test_main.cpp does).
#include "TestMetalMemory.hpp"
#include "model/Model.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <span>

using namespace splash;

namespace {
constexpr uint32_t kMaxContext = 8192;

// The wire limits main.mm serves the engine with, built exactly as protocolLimitsFor
// (runtime/engine/Bootstrap.mm) builds them from the loaded model's vocabulary and the context; the
// default ProtocolLimits{} allow fewer mask words than a large vocabulary's mask rows need, which no
// real engine is ever paired with.
protocol::ProtocolLimits protocolLimits(uint32_t vocabularySize) {
  protocol::ProtocolLimits limits;
  limits.maxPromptTokens = kMaxContext;
  limits.maxLogicalOutputTokens = kMaxContext;
  limits.maxTokenBatch = model::ExecutionLimits::maximumStepTokens;
  limits.maxSimulationTokens = model::ExecutionLimits::targetVerifyRows;
  limits.maxMaskWords =
      model::maskWordsPerToken(vocabularySize) * (model::ExecutionLimits::targetVerifyRows + 1);
  return limits;
}

[[noreturn]] void engineDefect(const char *where, const std::string &what) {
  std::fprintf(stderr, "splash engine defect (%s): %s\n", where, what.c_str());
  abort();
}

void checkEngine(test::LoopFixture &fixture) {
  if (!fixture.loop.engineHealthy())
    engineDefect("engine failed", fixture.loop.engineFailure());
  if (!fixture.loop.commandInFlight()) {
    try {
      fixture.cache.checkInvariants();
    } catch (const std::exception &error) {
      engineDefect("cache invariant", error.what());
    }
  }
}

// Ticks once as the transport does; with nothing to do, moves the awake clock to the next instant
// the loop or the tier acts on (LoopFixture::run).
void tick(test::LoopFixture &fixture) {
  const bool progressed = fixture.loop.tick();
  checkEngine(fixture);
  if (!progressed) {
    const std::optional<double> wakeup = fixture.loop.millisecondsUntilNextWakeup();
    double next = fixture.monotonic + 1.0;
    if (wakeup)
      next = std::max(fixture.monotonic, std::min(next, fixture.monotonic + *wakeup));
    if (fixture.tier)
      if (const auto landing = fixture.tier->nextLanding())
        next = std::max(fixture.monotonic, std::min(next, *landing));
    fixture.monotonic = next;
    if (fixture.tier)
      fixture.tier->land(fixture.monotonic);
    fixture.executor.land(fixture.monotonic);
  }
}
} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  if (size < 1)
    return -1;
  const uint8_t options = data[0];
  std::optional<test::LoopOptions> loopOptions;
  if (options & 1)
    loopOptions = test::LoopOptions{
        .tier = test::TierOptions{.capacity = 64, .transferLimit = 4, .persistent = (options & 2) != 0}};
  engine::NativeLoopConfig config;
  config.engine.maxContext = kMaxContext;
  // The vocabulary the Ready event announces (protocol::peer::kTestReady), so the engine's mask rows
  // and the protocol's mask limit describe the same model, as in production.
  config.engine.vocabularySize = protocol::peer::kTestReady.vocabularySize;
  test::LoopFixture fixture(config, {.pages = 128}, protocolLimits(config.engine.vocabularySize),
                            metal::kResidencyKeepAliveSeconds, std::move(loopOptions));
  if (options & 4)
    fixture.loop.announceReady(protocol::peer::kTestReady);

  size_t at = 1;
  bool open = true;
  while (open && at + 2 <= size) {
    size_t length = data[at] | (size_t{data[at + 1]} << 8);
    at += 2;
    if (length > size - at)
      length = size - at;
    open = fixture.loop.receive(std::span<const uint8_t>(data + at, length));
    at += length;
    checkEngine(fixture);
    const uint32_t ticks = at < size ? (data[at++] & 0x0f) : 4;
    for (uint32_t i = 0; open && i < ticks; ++i)
      tick(fixture);
  }
  if (open && fixture.loop.finishInput())
    for (uint32_t i = 0; i < 64 && !test::idle(fixture.loop); ++i)
      tick(fixture);
  return 0;
}
