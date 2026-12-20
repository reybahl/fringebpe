#ifndef FRINGEBPE_TESTS_NATIVE_H
#define FRINGEBPE_TESTS_NATIVE_H

#include "bpe.h"

#ifdef NDEBUG
#error "The native test suite requires assertions"
#endif

typedef struct {
    const uint8_t *data;
    size_t bytes;
    uint32_t vocab;
    uint32_t eot;
} TestModel;

size_t test_piece_length(const void *image, const uint8_t *s, size_t n);
void test_merges(const TestModel *model);
void test_scanner(const TestModel *model);
void test_streaming(const TestModel *model);

#endif
