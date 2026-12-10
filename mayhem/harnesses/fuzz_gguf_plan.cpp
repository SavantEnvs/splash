// Fuzzes the second stage of splash's GGUF loading: planning a downloaded model's images from its
// header (runtime/model/GgufImage.cpp). After GgufFile parses the
// header, the model check (ModelDescriptor.mm) and the loader (ModelFactory.cpp) call
// ggufTargetPlan(layout).images(file, options) for the family's layout: it holds the metadata to the
// family's geometry (MetadataCheck), then each tensor's name, shape and type, and lays out every image.
// The input is the GGUF file; it is planned against each family splash serves.
#include "model/GgufFile.hpp"
#include "model/GgufImage.hpp"
#include "model/GgufTarget.hpp"
#include "model/Flint.hpp"
#include "model/Qwen3_6Moe.hpp"
#include "model/Qwen3_8.hpp"
#include "model/WeightSource.hpp"

#include <cstdint>
#include <cstdlib>
#include <exception>
#include <string>
#include <unistd.h>

using namespace splash::model;

namespace {
std::string scratchFile(const uint8_t *data, size_t size) {
  const char *dir = std::getenv("TMPDIR");
  std::string path = std::string(dir && *dir ? dir : "/tmp") + "/splash-gguf-plan-XXXXXX";
  const int fd = mkstemp(path.data());
  if (fd < 0)
    return {};
  size_t done = 0;
  while (done < size) {
    const ssize_t n = write(fd, data + done, size - done);
    if (n <= 0)
      break;
    done += static_cast<size_t>(n);
  }
  close(fd);
  return path;
}

template <class Plan> void plan(const GgufFile &file, const Plan &target) {
  try {
    for (const gguf::Image &image : target.images(file, gguf::PlanOptions{}))
      (void)image;
  } catch (const GgufError &) {
    // The GGUF does not match the family: the model check names the mismatches and refuses it.
  }
}
} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  const std::string path = scratchFile(data, size);
  if (path.empty())
    return 0;
  try {
    WeightSource source(path, WeightReads::Cached);
    GgufFile file(source);
    // The families of ModelDescriptor.hpp kFamilies whose GGUFs gguf::planImages plans (the generic
    // ggufTargetPlan). Qwen4Exp and Inkling2Loop plan their own (Qwen4Exp.cpp, Inkling2LoopGguf.cpp),
    // which link the Metal weight loaders and cannot build off macOS.
    plan(file, ggufTargetPlan(Qwen3_8Layout{}));
    plan(file, ggufTargetPlan(Qwen3_6MoeLayout{}));
    plan(file, ggufTargetPlan(kQwen3_5_122BLayout));
    plan(file, ggufTargetPlan(FlintLayout{}));
  } catch (const GgufError &) {
  } catch (const std::system_error &) {
  }
  unlink(path.c_str());
  return 0;
}
