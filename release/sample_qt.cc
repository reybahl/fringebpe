#include "bpe.h"
#include "quicktok.hpp"

// Same timer and signal handler as the C kernels. Select the comparison
// model using the 4th word after TKB2's magic, outside quicktok's encoding.
extern "C" size_t tokenize(const void *image, const uint8_t *s, size_t n, uint32_t *, uint32_t,
                           uint32_t) {
    static auto qt = quicktok::Tokenizer::load_dir(
        "references/quicktok/data",
        static_cast<const uint8_t *>(image)[16] ? "o200k_base" : "cl100k_base");
    static std::vector<uint32_t> ids(n);
    ids.clear();
    qt.encode(s, n, ids);
    return ids.size();
}
