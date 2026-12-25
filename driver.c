// POSIX benchmark driver for trusted TKB2 images. Validate text before timing.
#define _POSIX_C_SOURCE 200809L
#include "bpe.h"
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    void *data;
    size_t size;
} Mapping;

static int map_file(const char *path, Mapping *mapping) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        perror(path);
        return 0;
    }
    struct stat st;
    if (fstat(fd, &st) != 0) {
        perror(path);
        close(fd);
        return 0;
    }
    if (st.st_size <= 0 || (uintmax_t)st.st_size > PTRDIFF_MAX) {
        fprintf(stderr, "Expected a nonempty, addressable file: %s\n", path);
        close(fd);
        return 0;
    }
    size_t n = (size_t)st.st_size;
    void *p = mmap(NULL, n, PROT_READ, MAP_PRIVATE, fd, 0);
    if (p == MAP_FAILED) {
        perror(path);
        close(fd);
        return 0;
    }
    close(fd);
    *mapping = (Mapping){p, n};
    return 1;
}

static int valid_utf8(const uint8_t *s, size_t n) {
    for (size_t i = 0; i < n;) {
        unsigned c = s[i++];
        if (c < 0x80) {
            continue;
        }
        if (c < 0xc2 || c > 0xf4) {
            return 0;
        }
        size_t more = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
        if (more > n - i) {
            return 0;
        }
        // Exclude overlong forms, surrogate code points and values above U+10FFFF.
        if ((c == 0xe0 && s[i] < 0xa0) || (c == 0xed && s[i] >= 0xa0) ||
            (c == 0xf0 && s[i] < 0x90) || (c == 0xf4 && s[i] >= 0x90)) {
            return 0;
        }
        for (size_t j = 0; j < more; j++) {
            if ((s[i++] & 0xc0) != 0x80) {
                return 0;
            }
        }
    }
    return 1;
}

static uint64_t now_ns(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)) {
        perror("clock_gettime");
        exit(2);
    }
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + (uint64_t)now.tv_nsec;
}

int main(int argc, char **argv) {
    if (argc != 5 || (strcmp(argv[3], "ids") && strcmp(argv[3], "count"))) {
        fprintf(stderr, "usage: driver model.tkb nonempty.txt ids|count iterations\n");
        return 2;
    }
    char *end;
    errno = 0;
    uintmax_t iterations = strtoumax(argv[4], &end, 10);
    if (errno || *end || !iterations || iterations > SIZE_MAX || argv[4][0] < '0' ||
        argv[4][0] > '9') {
        fprintf(stderr, "Expected a positive iteration count\n");
        return 2;
    }

    Mapping model = {0}, text = {0};
    uint32_t *out = NULL;
    int status = 2;
    if (!map_file(argv[1], &model) || !map_file(argv[2], &text)) {
        goto done;
    }
    const uint32_t *header = model.data;
    if (model.size < 128 || memcmp(model.data, "TKB2", 4) || header[1] != 2 ||
        header[2] != model.size) {
        fprintf(stderr, "Expected a trusted TKB2 image\n");
        goto done;
    }
    if (!valid_utf8(text.data, text.size)) {
        fprintf(stderr, "Input must be valid UTF-8\n");
        goto done;
    }
    if (!strcmp(argv[3], "ids")) {
        if (text.size > SIZE_MAX / sizeof(*out)) {
            goto done;
        }
        out = malloc(text.size * sizeof(*out));
        if (!out) {
            perror("malloc");
            goto done;
        }
    }

    size_t sum = 0;
    uint64_t start = now_ns();
    for (size_t i = 0; i < (size_t)iterations; i++) {
        size_t count = tokenize(model.data, text.data, text.size, out, 0, 0);
        sum += count;
        if (out && count) {
            sum += out[i % count];
        }
    }
    uint64_t elapsed = now_ns() - start;
    double mean = (double)elapsed / (double)iterations;
    double rate = elapsed ? (double)text.size * (double)iterations * 1000.0 / (double)elapsed : 0;
    printf("bytes %zu iterations %zu checksum %zu mean_ns %.1f MB/s %.1f\n", text.size,
           (size_t)iterations, sum, mean, rate);
    status = 0;
done:
    free(out);
    if (text.size) {
        munmap(text.data, text.size);
    }
    if (model.size) {
        munmap(model.data, model.size);
    }
    return status;
}
