// Fuzzes splash's engine wire protocol decoder (runtime/engine/Protocol.cpp): the incremental frame
// parser (FrameParser::consume) and every client message decoder behind decodeFrame (Request with
// prompt tokens, image spans, sampling options and masks; Cancel; MaskResponse; Status; Release;
// Stop). These are the bytes the Python server writes to the engine's pipe on behalf of HTTP clients.
#include "engine/Protocol.hpp"

#include <cstdint>
#include <cstdlib>
#include <span>
#include <utility>

using namespace splash::protocol;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  ProtocolLimits limits;
  // NativeRuntime validates its limits once and the codec relies on that (Protocol.hpp); the
  // defaults are the production ones.
  if (validateLimits(limits))
    abort();
  FrameParser parser(limits);
  std::span<const uint8_t> rest(data, size);
  while (!rest.empty()) {
    ParseStep step = parser.consume(rest);
    if (step.issue)
      return 0; // protocol-fatal: the connection closes; consume/finish after an issue is a logic_error
    if (step.consumedBytes == 0 && !step.frame)
      break;
    rest = rest.subspan(step.consumedBytes);
    if (step.frame) {
      auto message = decodeFrame(std::move(*step.frame), limits);
      if (message.issue && !message.value) {
        // Request-scoped issues keep framing; carry on with the next frame.
      }
    }
  }
  (void)parser.finish();
  return 0;
}
