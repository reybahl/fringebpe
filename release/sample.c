#define _GNU_SOURCE
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/time.h>
#include <ucontext.h>
#include "bpe.h"
static uintptr_t pc[50000];
static volatile sig_atomic_t used;

static void sample(int sig, siginfo_t *info, void *context) {
    (void)sig;
    (void)info;
    if (used >= 50000) {
        return;
    }
    ucontext_t *u = context;
#ifdef __aarch64__
    pc[used++] = u->uc_mcontext.pc;
#else
    pc[used++] = u->uc_mcontext.gregs[REG_RIP];
#endif
}

static void *load(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        abort();
    }
    fseek(f, 0, SEEK_END);
    *n = ftell(f);
    rewind(f);
    void *p = malloc(*n);
    if (!p || fread(p, 1, *n, f) != *n) {
        abort();
    }
    fclose(f);
    return p;
}

int main(int argc, char **argv) {
    size_t n;
    if (argc != 3) {
        return 2;
    }
    void *model = load(argv[1], &n), *data = load(argv[2], &n);
    uint32_t *out = calloc(n, 4);
    for (int k = 0; k < 20; k++) {
        tokenize(model, data, n, out, 0, 0);
    }
    struct sigaction sa = {.sa_sigaction = sample, .sa_flags = SA_SIGINFO};
    if (sigaction(SIGALRM, &sa, NULL)) {
        abort();
    }
    struct itimerval timer = {{0, 137}, {0, 137}};
    if (setitimer(ITIMER_REAL, &timer, NULL)) {
        abort();
    }
    while (used < 6500) {
        tokenize(model, data, n, out, 0, 0);
    }
    timer = (struct itimerval){0};
    setitimer(ITIMER_REAL, &timer, NULL);
    for (int i = 0; i < used; i++) {
        printf("%lx\n", (unsigned long)pc[i]);
    }
    free(model);
    free(data);
    free(out);
}
