// A deliberately simple BPE oracle for the bundled images. Read only exact
// one-byte trie edges for rank lookup. Never consult the production two-byte
// shortcut, prefix fallback list, compatibility tables, or DP state.
#include "native.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_WORD = 128, MAX_INPUT = 1024, EDGE_BYTES = 8, BYTE_VALUES = 256 };

typedef struct {
    uint8_t text[MAX_WORD];
    size_t length;
} Word;

typedef struct {
    const TestModel *model;
    const uint8_t *edges;
    size_t edge_count;
    uint32_t root;
    Word *words;
    size_t terminals;
} Dictionary;

// Decode the little-endian TKB2 fields independently of the runtime's casts.
static uint32_t read32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static const uint8_t *edge_at(const Dictionary *d, uint32_t base, uint8_t c) {
    size_t index = (size_t)base + c;
    assert(index < d->edge_count);
    const uint8_t *edge = d->edges + index * EDGE_BYTES;
    return edge[0] == c && read32(edge + 4) != 0 ? edge : NULL;
}

// A nonterminal stores the best shorter prefix, which must not be accepted
// when ranking the concatenation of two adjacent parts.
static uint32_t rank_of(const Dictionary *d, const uint8_t *text, size_t n) {
    uint32_t base = d->root;
    uint32_t terminal = 0;
    for (size_t i = 0; i < n; i++) {
        if (!base) {
            return UINT32_MAX;
        }
        const uint8_t *edge = edge_at(d, base, text[i]);
        if (!edge) {
            return UINT32_MAX;
        }
        base = read32(edge) >> 8;
        terminal = read32(edge + 4);
    }
    if ((terminal >> 24) != n) {
        return UINT32_MAX;
    }
    return (terminal & 0xffffffu) - 1;
}

// A DFS gives us an inverse vocabulary, including partial UTF-8 tokens.
// Check each path's inherited terminal, even for nodes that have no own ID.
static void enumerate(Dictionary *d, uint32_t base, uint8_t *path, size_t depth,
                      uint32_t inherited) {
    assert(depth < MAX_WORD);
    for (unsigned i = 0; i < BYTE_VALUES; i++) {
        const uint8_t *edge = edge_at(d, base, (uint8_t)i);
        if (!edge) {
            continue;
        }
        path[depth] = (uint8_t)i;
        uint32_t best = read32(edge + 4);
        if ((best >> 24) == depth + 1) {
            uint32_t id = (best & 0xffffffu) - 1;
            assert(id < d->model->vocab);
            Word *word = &d->words[id];
            assert(!word->length);
            word->length = depth + 1;
            memcpy(word->text, path, word->length);
            d->terminals++;
        } else {
            assert(best == inherited);
        }
        uint32_t child = read32(edge) >> 8;
        if (child) {
            enumerate(d, child, path, depth + 1, best);
        }
    }
}

static Dictionary dictionary(const TestModel *model) {
    const uint8_t *p = model->data;
    assert(model->bytes >= 128 && !memcmp(p, "TKB2", 4));
    assert(read32(p + 4) == 2 && read32(p + 8) == model->bytes);
    assert(read32(p + 12) == model->vocab);
    size_t trie = read32(p + 28), meta = read32(p + 32);
    size_t fast_bytes = BYTE_VALUES * BYTE_VALUES * EDGE_BYTES;
    assert(trie >= 128 && meta <= model->bytes && meta > trie + fast_bytes);
    Dictionary d = {.model = model,
                    .edges = p + trie,
                    .edge_count = (meta - trie - fast_bytes) / EDGE_BYTES,
                    .root = read32(p + 20),
                    .words = calloc(model->vocab, sizeof(Word))};
    assert(d.words && d.root);
    uint8_t path[MAX_WORD];
    enumerate(&d, d.root, path, 0, 0);
    assert(d.terminals == model->vocab);
    return d;
}

// Start from bytes. Replace just the minimum-ranked adjacent pair, breaking
// ties by its leftmost position. The two joins touching the new part are the
// only ranks that can change. This quadratic scan is intentionally small.
typedef struct {
    size_t begin;
    uint32_t id;
    uint32_t join;
} Part;

static uint32_t join_at(const Dictionary *d, const uint8_t *s, const Part *p, size_t n, size_t i) {
    if (i + 1 >= n) {
        return UINT32_MAX;
    }
    return rank_of(d, s + p[i].begin, p[i + 2].begin - p[i].begin);
}

static size_t reference(const Dictionary *d, const uint8_t *s, size_t n, uint32_t *ids) {
    assert(n && n <= MAX_INPUT);
    Part parts[MAX_INPUT + 1];
    for (size_t i = 0; i < n; i++) {
        uint32_t id = rank_of(d, s + i, 1);
        assert(id < BYTE_VALUES);
        parts[i] = (Part){i, id, UINT32_MAX};
    }
    parts[n] = (Part){n, 0, UINT32_MAX};
    for (size_t i = 0; i < n; i++) {
        parts[i].join = join_at(d, s, parts, n, i);
    }

    while (n > 1) {
        size_t first = 0;
        for (size_t i = 1; i < n - 1; i++) {
            if (parts[i].join < parts[first].join) {
                first = i;
            }
        }
        if (parts[first].join == UINT32_MAX) {
            break;
        }
        parts[first].id = parts[first].join;
        // Also move the end sentinel used by the final candidate.
        memmove(parts + first + 1, parts + first + 2, (n - first - 1) * sizeof(*parts));
        n--;
        if (first) {
            parts[first - 1].join = join_at(d, s, parts, n, first - 1);
        }
        parts[first].join = join_at(d, s, parts, n, first);
    }
    for (size_t i = 0; i < n; i++) {
        ids[i] = parts[i].id;
    }
    return n;
}

static void compare(const Dictionary *d, const uint8_t *s, size_t n) {
    uint32_t expected[MAX_INPUT], got[MAX_INPUT];
    size_t k = reference(d, s, n, expected);
    const void *image = d->model->data;
    size_t actual = raw_piece(image, s, n, got);
    if (actual != k || memcmp(got, expected, k * sizeof(*got))) {
        fprintf(stderr, "raw mismatch for %zu bytes, expected %zu tokens, got %zu\n", n, k, actual);
        for (size_t i = 0; i < n; i++) {
            fprintf(stderr, "%02x", (unsigned)s[i]);
        }
        fputc('\n', stderr);
        abort();
    }
    assert(raw_piece(image, s, n, NULL) == k);
    for (size_t i = 1; i < k; i++) {
        assert(pair_ok(image, got[i - 1], got[i]));
    }
}

static void check_vocabulary(const Dictionary *d) {
    const void *image = d->model->data;
    uint32_t ids[MAX_WORD];
    for (uint32_t id = 0; id < d->model->vocab; id++) {
        const Word *w = &d->words[id];
        assert(w->length && rank_of(d, w->text, w->length) == id);
        // Even without a direct vocabulary shortcut the merge process must
        // recover this token. This is required by the adjacency proof.
        assert(reference(d, w->text, w->length, ids) == 1 && ids[0] == id);
        assert(raw_piece(image, w->text, w->length, ids) == 1 && ids[0] == id);
        for (size_t at = 1; at < w->length; at++) {
            uint32_t a = rank_of(d, w->text, at);
            uint32_t b = rank_of(d, w->text + at, w->length - at);
            if (a != UINT32_MAX && b != UINT32_MAX) {
                assert(!pair_ok(image, a, b));
            }
        }
    }
}

static void check_pair(const Dictionary *d, uint32_t a, uint32_t b) {
    const Word *left = &d->words[a], *right = &d->words[b];
    uint8_t bytes[2 * MAX_WORD];
    uint32_t ids[2 * MAX_WORD];
    memcpy(bytes, left->text, left->length);
    memcpy(bytes + left->length, right->text, right->length);
    size_t length = left->length + right->length;
    size_t count = reference(d, bytes, length, ids);
    int survives = count == 2 && ids[0] == a && ids[1] == b;
    if (pair_ok(d->model->data, a, b) != survives) {
        fprintf(stderr, "pair mismatch for ranks %" PRIu32 " and %" PRIu32 "\n", a, b);
        abort();
    }
    uint32_t got[2 * MAX_WORD];
    assert(raw_piece(d->model->data, bytes, length, got) == count);
    assert(!memcmp(got, ids, count * sizeof(*ids)));
}

static uint32_t next_random(uint32_t *state) {
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

static void check_inputs(const Dictionary *d) {
    // Cover every two-byte start table entry, including non-text byte strings.
    for (uint32_t a = 0; a < BYTE_VALUES; a++) {
        for (uint32_t b = 0; b < BYTE_VALUES; b++) {
            check_pair(d, a, b);
        }
    }
    // On "aaa" an internal tie wins on the left and loses on the right.
    // Use a byte whose triple is absent, so no later merge hides the tie.
    size_t witnesses = 0;
    for (uint32_t id = 0; id < BYTE_VALUES; id++) {
        uint8_t c = d->words[id].text[0], run[] = {c, c, c};
        uint32_t twice = rank_of(d, run, 2);
        if (twice == UINT32_MAX || rank_of(d, run, 3) != UINT32_MAX) {
            continue;
        }
        assert(!pair_ok(d->model->data, id, twice));
        assert(pair_ok(d->model->data, twice, id));
        witnesses++;
    }
    assert(witnesses > 0);
    uint32_t seed = 0x92ed3a10;
    for (unsigned i = 0; i < 25000; i++) {
        uint32_t a = next_random(&seed) % d->model->vocab;
        uint32_t b = next_random(&seed) % d->model->vocab;
        check_pair(d, a, b);
        check_pair(d, b, a);
    }
    // Greedy failure followed by long token candidates exercises the ring
    // when the source and destination slots are exactly 128 bytes apart.
    uint8_t input[MAX_INPUT];
    memset(input, ' ', sizeof input);
    memcpy(input, "abcde", 5);
    for (size_t n = 126; n <= 131; n++) {
        compare(d, input, n + 5);
    }
    compare(d, input, sizeof input);
    const char *units[] = {"-", " ", "\t", "ab", "abcde", "\r\n", "<|", "aaab"};
    for (size_t i = 0; i < sizeof units / sizeof units[0]; i++) {
        size_t period = strlen(units[i]);
        for (size_t j = 0; j < sizeof input; j++) {
            input[j] = (uint8_t)units[i][j % period];
        }
        for (size_t n = 511; n <= 513; n++) {
            compare(d, input, n);
        }
        input[512] = 0;
        compare(d, input, sizeof input);
    }
}

void test_merges(const TestModel *model) {
    Dictionary d = dictionary(model);
    check_vocabulary(&d);
    check_inputs(&d);
    printf("Verified %" PRIu32 " vocabulary entries, all byte pairs and 50000 token pairs\n",
           model->vocab);
    free(d.words);
}
