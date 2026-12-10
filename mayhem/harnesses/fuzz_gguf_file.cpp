// Fuzzes splash's GGUF v3 header parser (runtime/model/GgufFile.cpp): the metadata key/value table
// (scalars, strings, arrays), the tensor table, split.* keys and the prism.hadamard rotation keys --
// the bytes of a model file a user downloads. The input is written to a scratch file under $TMPDIR
// and opened the way the loader opens a model (WeightSource + GgufFile).
#include "model/GgufFile.hpp"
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
  std::string path = std::string(dir && *dir ? dir : "/tmp") + "/splash-gguf-XXXXXX";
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
} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  const std::string path = scratchFile(data, size);
  if (path.empty())
    return 0;
  try {
    // Cached reads: Linux has no F_NOCACHE; the parser reads the same bytes either way.
    WeightSource source(path, WeightReads::Cached);
    GgufFile file(source);
    const GgufMetadata &metadata = file.metadata();
    try {
      (void)metadata.architecture();
    } catch (const std::exception &) {
    }
    (void)metadata.unsignedValue("general.alignment");
    (void)metadata.floatValue("general.rope_freq_base");
    (void)metadata.stringValue("general.name");
    for (const auto &[key, value] : metadata.unsigneds)
      (void)file.numericArray(key);
    if (const auto &rotation = file.rotation())
      (void)rotation->signs.size();
    for (const GgufTensor &tensor : file.tensors()) {
      (void)file.find(tensor.name);
      try {
        (void)tensor.rows();
        (void)tensor.elements();
      } catch (const std::exception &) {
      }
    }
  } catch (const std::exception &) {
    // GgufError / std::runtime_error: a malformed file is rejected, as the loader rejects it.
  }
  unlink(path.c_str());
  return 0;
}
