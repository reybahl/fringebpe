// Exercise checkpoints as a caller would, including keeping the witness
// byte in the uncommitted tail and replaying it on the next update.
#include "native.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    size_t bytes;
    size_t tokens;
} Checkpoint;

static int boundary(const uint8_t *text, size_t n, size_t i) {
    return i == n || (text[i] & 0xc0) != 0x80;
}

// Reuse only the committed tokens. Compare their IDs as well as the total
// count, since a wrong seam can replace two tokens with two different ones.
static Checkpoint append(const void *model, const uint8_t *text, size_t end, uint32_t allow,
                         Checkpoint old, uint32_t *cache, uint32_t *fresh) {
    assert(old.bytes <= end && old.tokens <= old.bytes);
    assert(boundary(text, end, old.bytes));
    const uint8_t *tail = text + old.bytes;
    size_t length = end - old.bytes;
    size_t cut = SIZE_MAX, committed = SIZE_MAX;
    size_t delta = advance(model, tail, length, allow, 0, &cut, &committed);
    assert(cut == stable_cut(tail, length));
    assert(cut <= length && committed <= cut && committed <= delta);
    assert(!cut || cut < length);
    assert(boundary(tail, length, cut));
    size_t total = tokenize(model, text, end, fresh, allow, 0);
    assert(delta == total - old.tokens && total >= old.tokens);
    assert(tokenize(model, tail, cut, cache + old.tokens, allow, 0) == committed);
    Checkpoint next = {old.bytes + cut, old.tokens + committed};
    size_t pending =
        tokenize(model, text + next.bytes, end - next.bytes, cache + next.tokens, allow, 0);
    assert(next.tokens + pending == total);
    assert(!memcmp(cache, fresh, total * sizeof(*cache)));
    return next;
}

static void check_partitions(const void *model, const uint8_t *text, size_t n, uint32_t allow) {
    uint32_t *cache = malloc(n * sizeof(*cache)), *fresh = malloc(n * sizeof(*fresh));
    assert(cache && fresh);
    // Enumerate every three-chunk partition, including empty chunks and
    // cuts inside special-token text, but never bisect a UTF-8 scalar.
    for (size_t i = 0; i <= n; i++) {
        if (!boundary(text, n, i)) {
            continue;
        }
        Checkpoint first = append(model, text, i, allow, (Checkpoint){0}, cache, fresh);
        for (size_t j = i; j <= n; j++) {
            if (!boundary(text, n, j)) {
                continue;
            }
            Checkpoint second = append(model, text, j, allow, first, cache, fresh);
            append(model, text, n, allow, second, cache, fresh);
        }
    }
    // Now grow one code point at a time. This repeatedly exercises the
    // same checkpoint before a later digit or newline makes progress.
    Checkpoint saved = {0};
    for (size_t i = 1; i <= n; i++) {
        if (boundary(text, n, i)) {
            saved = append(model, text, i, allow, saved, cache, fresh);
        }
    }
    free(fresh);
    free(cache);
}

static void check_witnesses(const void *model) {
    // These byte offsets are part of the caller's cache contract.
    static const struct {
        const char *s;
        size_t cut;
    } cases[] = {
        {"", 0},
        {"0", 0},
        {"1a", 1},
        {"12", 0},
        {"12!", 2},
        {"1234.", 4},
        {"1٣", 0},
        {"1字", 0},
        {"\r\n", 0},
        {"\r\nx", 2},
        {"a\n ", 0},
        {"a\n\t", 0},
        {"a\n/", 0},
        {"a\n\v", 0},
        {"a\n\f", 0},
        {"x1a\n/", 2},
        {"x1a\n\rZ", 5},
        {"中\na", 4},
        {"7<|endoftext|>", 1},
    };

    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const uint8_t *s = (const uint8_t *)cases[i].s;
        size_t len = strlen(cases[i].s);
        assert(stable_cut(s, len) == cases[i].cut);
    }
    // Editing the witness can invalidate a previously valid checkpoint.
    // For example, "12!" has a cut after 12, while "123" is one number.
    const uint8_t old[] = "12!", changed[] = "123";
    assert(stable_cut(old, 3) == 2 && stable_cut(changed, 3) == 0);
    assert(count_tokens(model, changed, 3, 0, 0) == 1);
    assert(count_tokens(model, old, 2, 0, 0) + count_tokens(model, changed + 2, 1, 0, 0) == 2);
}

static void check_denial(const void *model) {
    // Denial can occur before or after the cut. A failed update must leave
    // the caller's saved byte and token positions untouched in either case.
    const char *inputs[] = {"<|endoftext|>\nnext", "1<|endoftext|>", "<|endoftext|>",
                            "<|endofprompt|>1x<|endoftext|>"};
    for (size_t i = 0; i < sizeof inputs / sizeof inputs[0]; i++) {
        const uint8_t *s = (const uint8_t *)inputs[i];
        size_t n = strlen(inputs[i]);
        size_t bytes = 17, tokens = 5;
        assert(advance(model, s, n, 31, 1, &bytes, &tokens) == SIZE_MAX);
        assert(bytes == 17 && tokens == 5);
        assert(advance(model, s, n, 31, 0, &bytes, &tokens) == count_tokens(model, s, n, 31, 0));
        assert(bytes == stable_cut(s, n));
        assert(tokens == count_tokens(model, s, bytes, 31, 0));
    }
}

static void check_delayed_decisions(const void *model) {
    // The right context that changes a pretoken can be much farther away
    // than the maximum token length. No intermediate cut is justified.
    const char *starts[] = {"中", "\n", "don't", "\u0301"};
    const uint8_t fills[] = {'A', ' ', 'a', 'Z'};
    const size_t widths[] = {127, 128, 129, 511, 512, 513, 4096};
    for (size_t i = 0; i < sizeof starts / sizeof starts[0]; i++) {
        size_t prefix = strlen(starts[i]);
        for (size_t j = 0; j < sizeof widths / sizeof widths[0]; j++) {
            size_t n = prefix + widths[j];
            uint8_t *text = malloc(n + 1);
            uint32_t *cache = malloc((n + 1) * sizeof(*cache)),
                     *fresh = malloc((n + 1) * sizeof(*fresh));
            assert(text && cache && fresh);
            memcpy(text, starts[i], prefix);
            memset(text + prefix, fills[i], widths[j]);
            text[n] = 'a';
            Checkpoint before = append(model, text, n, 0, (Checkpoint){0}, cache, fresh);
            assert(before.bytes == 0 && before.tokens == 0);
            append(model, text, n + 1, 0, before, cache, fresh);
            free(fresh);
            free(cache);
            free(text);
        }
    }
}

void test_streaming(const TestModel *model) {
    const char *samples[] = {
        "tool42\n  result: 1.25\r\nend",         "foo'LLbar1234\n!\r\n//abc",
        "中AVa \u0301A👩🏽‍💻٣Ⅳ½4", "1<|endoftext|>\n<|endofprompt|>2x",
        "a9<|fim_prefix|>b<|fim_suffix|>c",      "7<|fim_middle|><|endoftext|>!",
    };
    for (size_t i = 0; i < sizeof samples / sizeof samples[0]; i++) {
        const uint8_t *s = (const uint8_t *)samples[i];
        size_t n = strlen(samples[i]);
        check_partitions(model->data, s, n, 0);
        check_partitions(model->data, s, n, 31);
        check_partitions(model->data, s, n, 5);
    }
    const uint8_t embedded[] = {'1', 0, 'a', '\n', 0, '2', 0};
    check_partitions(model->data, embedded, sizeof embedded, 0);
    check_witnesses(model->data);
    check_denial(model->data);
    check_delayed_decisions(model->data);
    puts("Checkpoint reuse, partial markers, witness edits and denial passed");
}
