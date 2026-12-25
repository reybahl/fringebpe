// Exercise the public C API with exact-size heap buffers so ASan can check
// both ends without CPython's padding or the final partial page of an mmap.
#include "native.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_input(const void *model, const uint8_t *s, size_t n) {
    uint32_t *out = malloc(n * sizeof(*out));
    assert(out);
    size_t k = tokenize(model, s, n, out, 0, 0);
    assert(k > 0 && k <= n);
    assert(count_tokens(model, s, n, 0, 0) == k);
    size_t cut, committed;
    assert(advance(model, s, n, 0, 0, &cut, &committed) == k);
    assert(cut <= n && committed <= k);
    assert(count_tokens(model, s, cut, 0, 0) == committed);
    size_t raw = raw_piece(model, s, n, out);
    assert(raw > 0 && raw <= n && raw == raw_piece(model, s, n, NULL));
    free(out);
}

static void test_model(const char *path, uint32_t vocab, uint32_t eot) {
    FILE *file = fopen(path, "rb");
    assert(file);
    assert(fseek(file, 0, SEEK_END) == 0);
    long bytes = ftell(file);
    assert(bytes > 0);
    rewind(file);
    void *model = malloc((size_t)bytes);
    assert(model && fread(model, 1, (size_t)bytes, file) == (size_t)bytes);
    assert(fclose(file) == 0);

    size_t cut = 1, committed = 1;
    assert(tokenize(model, NULL, 0, NULL, 0, 0) == 0);
    assert(advance(model, NULL, 0, 0, 0, &cut, &committed) == 0);
    assert(!cut && !committed);
    assert(raw_piece(model, NULL, 0, NULL) == 0);
    assert(!pair_ok(model, 0, vocab));
    assert(!pair_ok(model, eot, 0));
    assert(!pair_ok(model, UINT32_MAX, UINT32_MAX));
    const uint8_t special[] = "<|endoftext|>";
    uint32_t ids[sizeof special];
    assert(tokenize(model, special, sizeof special - 1, ids, 1, 0) == 1 && ids[0] == eot);
    assert(tokenize(model, special, sizeof special - 1, ids, 1, 1) == SIZE_MAX);
    const uint8_t abcde[] = "abcde";
    assert(tokenize(model, abcde, 5, ids, 0, 0) == 2);
    assert(ids[0] == (vocab == 199998 ? 26682u : 13997u));
    assert(ids[1] == (vocab == 199998 ? 613u : 451u));
    assert(pair_ok(model, ids[0], ids[1]));
    const uint8_t tail[] = {0,    '\r', '\n', ' ',  0xc5, 0xbf, 0xe4,
                            0xb8, 0xad, 0xf0, 0x9f, 0x98, 0x80};
    for (size_t n = 1; n <= 640; n++) {
        uint8_t *s = malloc(n);
        assert(s);
        memset(s, '-', n);
        test_input(model, s, n);
        memset(s, 'A', n);
        if (n >= sizeof tail) {
            memcpy(s + n - sizeof tail, tail, sizeof tail);
        }
        test_input(model, s, n);
        free(s);
    }
    const TestModel fixture = {model, (size_t)bytes, vocab, eot};
#ifndef FRINGEBPE_SANITIZER
    // The exhaustive oracle runs in make test; sanitizers focus on buffer boundaries.
    test_merges(&fixture);
#endif
    test_scanner(&fixture);
    test_streaming(&fixture);
    free(model);
    printf("Native ownership and bounds checks passed for %s\n", path);
}

int main(void) {
    test_model("cl100k_base.tkb", 100256, 100257);
    test_model("o200k_base.tkb", 199998, 199999);
    return 0;
}
