#include "native.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Represent each expected split with a vertical bar. Both annotations must
// spell the same input when stripped. Cases shared by both models omit o200k.
typedef struct {
    const char *cl;
    const char *o;
} Split;

static const Split splits[] = {
    {"ABCdefGHI", "ABCdef|GHI"},
    {"中AV", "中|AV"},
    {"中AVa", NULL},
    {"\u0301ABC", "\u0301|ABC"},
    {"a|\u0301Bc", "a\u0301|Bc"},
    {"𐐀𐐨𐐀", "𐐀𐐨|𐐀"},
    {"👋𐐀A字x", NULL},
    {"Hi|👩🏽‍💻| there", NULL},
    {"ال|ْع|َر|َب|ِي|َّ|ة|ُ", "الْعَرَبِيَّةُ"},
    {"x|'ſ", "x'ſ"},
    {"foo|'LL|bar", "foo'LL|bar"},
    {"'re|issue", "'reissue"},
    {"'t|'s", "'t's"},
    {"GITHUB|_actions|42", NULL},
    {"abc|١٢3|四", NULL},
    {"٣Ⅳ½|4", NULL},
    {"123|456|7|abc", NULL},
    {"\xc2\x85|\u00a0word", NULL},
    {"\n  ", "\n|  "},
    {" \r\n| | word", NULL},
    {"  |\t|;", NULL},
    {"!\r\n|///?", "!\r\n///|?"},
    {" | /\r\n|//|data", " | /\r\n//|data"},
};

static size_t strip_marks(const char *annotation, uint8_t *bytes) {
    size_t n = 0;
    for (; *annotation; annotation++) {
        if (*annotation != '|') {
            bytes[n++] = (uint8_t)*annotation;
        }
    }
    return n;
}

static void check_split(const TestModel *model, const Split *split) {
    const char *expected = (model->eot == 199999 && split->o) ? split->o : split->cl;
    size_t capacity = strlen(expected);
    uint8_t *bytes = malloc(capacity);
    assert(bytes);
    size_t n = strip_marks(expected, bytes);
    if (split->o) {
        uint8_t *other = malloc(strlen(split->cl));
        assert(other);
        assert(strip_marks(split->cl, other) == n && !memcmp(bytes, other, n));
        free(other);
    }
    size_t pos = 0;
    for (const char *span = expected; *span;) {
        size_t want = strcspn(span, "|");
        size_t got = test_piece_length(model->data, bytes + pos, n - pos);
        if (!want || got != want) {
            fprintf(stderr, "Split %s at offset %zu: expected %zu bytes, got %zu\n", expected, pos,
                    want, got);
            abort();
        }
        pos += want;
        span += want;
        if (*span) {
            span++;
        }
    }
    assert(pos == n);
    free(bytes);
}

static void check_vector_edges(const TestModel *model) {
    // Alignments 0..31 exercise the NEON and AVX2 paths. Keep the tested
    // suffix at the allocation boundary so ASan sees any speculative overread.
    const size_t widths[] = {1, 2, 3, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129};
    for (size_t i = 0; i < sizeof widths / sizeof widths[0]; i++) {
        size_t width = widths[i];
        for (size_t offset = 0; offset < 32; offset++) {
            const uint8_t suffix[] = {'a', 0xcc, 0x81, 'B', '!'};
            size_t n = width + sizeof suffix;
            uint8_t *allocation = malloc(offset + n);
            assert(allocation);
            uint8_t *s = allocation + offset;
            memset(s, 'A', width);
            memcpy(s + width, suffix, sizeof suffix);
            // cl stops at the combining mark. o includes it in the
            // lowercase run and then stops at uppercase B.
            size_t want = width + (model->eot == 199999 ? 3u : 1u);
            assert(test_piece_length(model->data, s, n) == want);
            assert(test_piece_length(model->data, s, width) == width);
            memset(s, 'a', n);
            assert(test_piece_length(model->data, s, n) == n);
            s[width] = 0;
            assert(test_piece_length(model->data, s, n) == width);
            free(allocation);
        }
    }
}

static void check_specials(const TestModel *model) {
    static const char *const literals[] = {"<|endoftext|>", "<|endofprompt|>", "<|fim_prefix|>",
                                           "<|fim_middle|>", "<|fim_suffix|>"};
    static const uint32_t cl[] = {100257, 100276, 100258, 100259, 100260};
    static const uint32_t o[] = {199999, 200018, 0, 0, 0};
    const uint32_t *registered = model->eot == 199999 ? o : cl;
    for (unsigned i = 0; i < 5; i++) {
        const uint8_t *text = (const uint8_t *)literals[i];
        size_t n = strlen(literals[i]);
        uint32_t plain[32], got[32];
        assert(n <= 32);
        size_t ordinary = tokenize(model->data, text, n, plain, 0, 0);
        unsigned bit = registered[i] ? (1u << i) : 0;
        for (uint32_t allow = 0; allow < 32; allow++) {
            for (uint32_t deny = 0; deny < 32; deny++) {
                size_t count = tokenize(model->data, text, n, got, allow, deny);
                assert(count_tokens(model->data, text, n, allow, deny) == count);
                if (deny & bit) {
                    assert(count == SIZE_MAX);
                } else if (allow & bit) {
                    assert(count == 1 && got[0] == registered[i]);
                } else {
                    assert(count == ordinary && !memcmp(plain, got, count * sizeof(*got)));
                }
            }
        }
        // A partial marker at EOF remains ordinary even when every
        // registered special is forbidden.
        for (size_t k = 1; k < n; k++) {
            size_t partial = tokenize(model->data, text, k, got, 0, 31);
            assert(partial == tokenize(model->data, text, k, plain, 0, 0));
            assert(!memcmp(plain, got, partial * sizeof(*got)));
        }
    }
}

void test_scanner(const TestModel *model) {
    assert(test_piece_length(model->data, NULL, 0) == 0);
    for (size_t i = 0; i < sizeof splits / sizeof splits[0]; i++) {
        check_split(model, &splits[i]);
    }
    check_vector_edges(model);
    check_specials(model);
    puts("Scanner splits, vector boundaries and special-token policies passed");
}
