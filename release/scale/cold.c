// Fresh process per engine and model. Cache state of the filesystem is uncontrolled.
// Use the same read-only input mapping in both native count paths.
#define _POSIX_C_SOURCE 200809L
#include "bpe.h"
#include "quicktok.h"
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    void *data;
    size_t bytes;
} Mapping;

static Mapping load(const char *path) {
    struct stat st;
    int fd = open(path, O_RDONLY);
    if (fd < 0 || fstat(fd, &st) || st.st_size < 1) {
        perror(path);
        exit(1);
    }
    size_t bytes = (size_t)st.st_size;
    void *data = mmap(NULL, bytes, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (data == MAP_FAILED) {
        perror(path);
        exit(1);
    }
    return (Mapping){data, bytes};
}

static long peak_kib(void) {
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage)) {
        abort();
    }
    return usage.ru_maxrss;
}

static uint64_t nanoseconds(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC_RAW, &t)) {
        abort();
    }
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

static size_t count(const Mapping *model, qt_tokenizer *qt, const Mapping *text) {
    return qt ? qt_count(qt, text->data, text->bytes)
              : count_tokens(model->data, text->data, text->bytes, 0, 0);
}

int main(int argc, char **argv) {
    if (argc != 4) {
        return 2;
    }
    const char *engine = argv[1], *name = argv[2];
    Mapping prompt = load("references/agent.jsonl");
    Mapping corpus = load("/corpus/agent");
    Mapping model = {0};
    qt_tokenizer *qt = NULL;
    long baseline = peak_kib();
    uint64_t start = nanoseconds();
    if (strcmp(engine, "quicktok") == 0) {
        char err[512] = {0};
        qt = qt_load_dir("references/quicktok/data", name, err, sizeof err);
        if (!qt) {
            fprintf(stderr, "%s\n", err);
            return 1;
        }
    } else if (strcmp(engine, "fringebpe") == 0) {
        char path[64];
        int size = snprintf(path, sizeof path, "%s.tkb", name);
        if (size < 0 || (size_t)size >= sizeof path) {
            abort();
        }
        model = load(path);
        if (model.bytes < 128 || memcmp(model.data, "TKB2", 4)) {
            abort();
        }
    } else {
        return 2;
    }
    uint64_t loaded = nanoseconds();
    size_t first = count(&model, qt, &prompt);
    uint64_t encoded = nanoseconds();
    long first_peak = peak_kib();
    size_t whole = count(&model, qt, &corpus);
    long peak = peak_kib();
    int cl = strcmp(name, "cl100k_base") == 0;
    if (first != (cl ? 34984u : 35212u) || whole != (cl ? 7349495u : 7400013u)) {
        abort();
    }
    printf("native_count,%s,%s,%s,%" PRIu64 ",%" PRIu64 ",%ld,%ld,%ld\n", name, engine, argv[3],
           loaded - start, encoded - loaded, baseline, first_peak, peak);
    if (qt) {
        qt_tokenizer_free(qt);
    }
    if (model.bytes) {
        munmap(model.data, model.bytes);
    }
    munmap(prompt.data, prompt.bytes);
    munmap(corpus.data, corpus.bytes);
    return 0;
}
