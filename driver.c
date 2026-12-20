// POSIX benchmark driver. Use only with a trusted generated TKB2 file.
#include "bpe.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
static const uint8_t *map_file(const char *path, size_t *n) {
    int fd = open(path, O_RDONLY);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) || st.st_size < 1) {
        perror(path);
        exit(2);
    }
    *n = (size_t)st.st_size;
    void *p = mmap(NULL, *n, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (p == MAP_FAILED) {
        perror("mmap");
        exit(2);
    }
    return p;
}
int main(int argc, char **argv) {
    if (argc != 5 || (strcmp(argv[3], "ids") && strcmp(argv[3], "count"))) {
        fprintf(stderr, "usage: driver model.tkb nonempty.txt ids|count iterations\n");
        return 2;
    }
    size_t n, m;
    const uint8_t *image = map_file(argv[1], &m), *s = map_file(argv[2], &n);
    if (m < 128 || memcmp(image, "TKB2", 4) || ((const uint32_t *)image)[2] != m ||
        n > SIZE_MAX / 4)
        return 2;
    int encode = !strcmp(argv[3], "ids");
    uint32_t *out = encode ? malloc(n * sizeof(*out)) : NULL;
    if (encode && !out)
        return 2;
    size_t k = strtoul(argv[4], NULL, 10), sum = 0;
    for (size_t i = 0; i < k; i++) {
        size_t z = tokenize(image, s, n, out, 0, 0);
        sum += z;
        if (encode && z)
            sum += out[i % z];
    }
    printf("bytes %zu iterations %zu checksum %zu\n", n, k, sum);
    free(out);
    munmap((void *)s, n);
    munmap((void *)image, m);
    return 0;
}
