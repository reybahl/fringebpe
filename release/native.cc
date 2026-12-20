#include "bpe.h"
#include "quicktok.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <sched.h>
#include <sys/resource.h>
#include <time.h>
#include <vector>

extern "C" size_t ascii_tokenize(const void *, const uint8_t *, size_t, uint32_t *, uint32_t,
                                 uint32_t);
using Buf = std::vector<uint32_t>;

struct Run {
    const void *model;
    quicktok::Tokenizer *qt;
    const uint8_t *text;
    size_t bytes;
    Buf out;
};

extern "C" size_t quicktok_preallocated(Run *r) {
    r->out.clear();
    r->qt->encode(r->text, r->bytes, r->out);
    return r->out.size();
}

extern "C" size_t baseline_preallocated(Run *r) {
    return tokenize(r->model, r->text, r->bytes, r->out.data(), 0, 0);
}

extern "C" size_t ascii_preallocated(Run *r) {
    return ascii_tokenize(r->model, r->text, r->bytes, r->out.data(), 0, 0);
}

static uint64_t ns(clockid_t c) {
    timespec t;
    if (clock_gettime(c, &t)) {
        abort();
    }
    return t.tv_sec * 1000000000ull + t.tv_nsec;
}

static std::string readfile(const std::string &name) {
    std::ifstream f(name, std::ios::binary);
    if (!f) {
        throw std::runtime_error(name);
    }
    return {std::istreambuf_iterator<char>(f), {}};
}

int main(int argc, char **argv) {
    if (argc < 2) {
        return 2;
    }
    int cpu = std::stoi(getenv("CPU"));
    cpu_set_t cpus;
    CPU_ZERO(&cpus);
    CPU_SET(cpu, &cpus);
    if (sched_setaffinity(0, sizeof(cpus), &cpus) || sched_getaffinity(0, sizeof(cpus), &cpus) ||
        CPU_COUNT(&cpus) != 1 || !CPU_ISSET(cpu, &cpus)) {
        abort();
    }
    std::mt19937 rng(22120);
    std::array<size_t (*)(Run *), 3> funcs = {baseline_preallocated, ascii_preallocated,
                                              quicktok_preallocated};
    const char *labels[] = {"baseline", "ascii", "quicktok"};
    std::cout << "model,corpus,trial,order,engine,bytes,ids,reps,wall_ns,cpu_ns,involuntary,cpu\n";
    for (std::string name : {"cl100k_base", "o200k_base"}) {
        auto qt = quicktok::Tokenizer::load_dir("references/quicktok/data", name);
        auto model = readfile(name + ".tkb");
        if ((uintptr_t)model.data() & 7) {
            abort();
        }
        for (int arg = 1; arg < argc; arg++) {
            const std::string key = argv[arg];
            auto s = readfile("/tmp/corpus/" + key);
            auto ref = readfile("/tmp/corpus/" + name + "-" + key);
            Run r{model.data(), &qt, (const uint8_t *)s.data(), s.size(), Buf(s.size())};
            // Each engine owns a separate pre-touched vector, size/capacity n at start.
            Run jobs[] = {r, r, r};
            uint32_t *pointers[3];
            int repeats[3];
            for (int j = 0; j < 3; j++) {
                auto &job = jobs[j];
                pointers[j] = job.out.data();
                if (job.out.capacity() != s.size()) {
                    abort();
                }
                for (int i = 0; i < 6; i++) {
                    size_t got = funcs[j](&job);
                    if (got * 4 != ref.size() || memcmp(job.out.data(), ref.data(), ref.size()) ||
                        job.out.data() != pointers[j]) {
                        abort();
                    }
                }
                auto t = ns(CLOCK_MONOTONIC_RAW);
                for (int i = 0; i < 5; i++) {
                    funcs[j](&job);
                }
                repeats[j] =
                    std::clamp(int(5 * 10000000ull / (ns(CLOCK_MONOTONIC_RAW) - t)), 1, 4096);
            }
            // Six permutations, repeated five times. Randomize blocks of six.
            for (int block = 0; block < 5; block++) {
                std::array<int, 3> perm{0, 1, 2};
                std::vector<std::array<int, 3>> orders;
                do {
                    orders.push_back(perm);
                } while (std::next_permutation(perm.begin(), perm.end()));
                std::shuffle(orders.begin(), orders.end(), rng);
                for (int row = 0; row < 6; row++) {
                    for (int pos = 0; pos < 3; pos++) {
                        int j = orders[row][pos];
                        auto &job = jobs[j];
                        auto fn = funcs[j];
                        size_t sum = 0;
                        struct rusage start, stop;
                        fn(&job);
                        getrusage(RUSAGE_THREAD, &start);
                        auto cpu0 = ns(CLOCK_THREAD_CPUTIME_ID), t = ns(CLOCK_MONOTONIC_RAW);
                        for (int i = 0; i < repeats[j]; i++) {
                            sum += fn(&job);
                        }
                        auto wall = ns(CLOCK_MONOTONIC_RAW) - t,
                             elapsed = ns(CLOCK_THREAD_CPUTIME_ID) - cpu0;
                        getrusage(RUSAGE_THREAD, &stop);
                        if (sum * 4 != ref.size() * repeats[j] || job.out.data() != pointers[j] ||
                            job.out.capacity() != s.size() ||
                            memcmp(job.out.data(), ref.data(), ref.size()) ||
                            sched_getcpu() != cpu) {
                            abort();
                        }
                        std::cout << name << ',' << key << ',' << block * 6 + row << ',' << pos
                                  << ',' << labels[j] << ',' << s.size() << ',' << ref.size() / 4
                                  << ',' << repeats[j] << ',' << wall << ',' << elapsed << ','
                                  << stop.ru_nivcsw - start.ru_nivcsw << ',' << cpu << '\n';
                    }
                }
            }
            std::cout.flush();
        }
    }
}
