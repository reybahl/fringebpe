// Compare complete buffers and individual sessions. Never time a failed ID check.
#include "bpe.h"
#include "quicktok.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <sched.h>
#include <stdexcept>
#include <string>
#include <time.h>
#include <vector>

using Ids = std::vector<uint32_t>;

static void require(bool ok) {
    if (!ok) {
        throw std::runtime_error("scale benchmark invariant failed");
    }
}

template <class T> static std::vector<T> read_file(const std::string &path) {
    std::ifstream f(path, std::ios::ate | std::ios::binary);
    auto bytes = f.tellg();
    require(bytes > 0 && static_cast<size_t>(bytes) % sizeof(T) == 0);
    std::vector<T> result(static_cast<size_t>(bytes) / sizeof(T));
    f.seekg(0);
    require(bool(f.read(reinterpret_cast<char *>(result.data()), bytes)));
    return result;
}

static uint64_t now(clockid_t clock) {
    timespec ts;
    require(!clock_gettime(clock, &ts));
    return static_cast<uint64_t>(ts.tv_sec) * 1000000000ULL + ts.tv_nsec;
}

struct Benchmark {
    std::string name;
    std::vector<uint8_t> image;
    quicktok::Tokenizer qt;
    std::mt19937 rng{3851};

    explicit Benchmark(const std::string &model)
        : name(model), image(read_file<uint8_t>(model + ".tkb")),
          qt(quicktok::Tokenizer::load_dir("references/quicktok/data", model)) {}

    void measure(const std::string &key, int sample, const uint8_t *s, size_t n,
                 const uint32_t *ref, size_t tokens, int rounds) {
        Ids buffers[2] = {Ids(n), Ids(n)};
        const uint32_t *starts[] = {buffers[0].data(), buffers[1].data()};
        const char *labels[] = {"fringebpe", "quicktok"};
        bool exact[2] = {true, true};
        int first = 0;
        for (int t = -2; t < rounds; t++) {
            first = (t % 2 == 0) ? static_cast<int>(rng() & 1) : 1 - first;
            for (int pos = 0; pos < 2; pos++) {
                int j = first ^ pos;
                if (!exact[j]) {
                    continue;
                }
                auto &out = buffers[j];
                auto cpu = now(CLOCK_THREAD_CPUTIME_ID), start = now(CLOCK_MONOTONIC_RAW);
                size_t k;
                if (j == 0) {
                    k = tokenize(image.data(), s, n, out.data(), 0, 0);
                } else {
                    out.clear();
                    qt.encode(s, n, out);
                    k = out.size();
                }
                auto elapsed = now(CLOCK_MONOTONIC_RAW) - start,
                     thread = now(CLOCK_THREAD_CPUTIME_ID) - cpu;
                require(out.data() == starts[j] && out.capacity() == n && k <= n);
                if (k != tokens || memcmp(ref, out.data(), tokens * 4) != 0) {
                    size_t i = 0;
                    while (i < std::min(k, tokens) && ref[i] == out[i]) {
                        i++;
                    }
                    std::cerr << "Mismatch " << name << " " << key << " " << sample << " "
                              << labels[j] << " index " << i << " count " << k << " expected "
                              << tokens << "\n";
                    require(j != 0 && t == -2);
                    exact[j] = false;
                    continue;
                }
                if (t >= 0) {
                    std::cout << name << ',' << key << ',' << sample << ',' << t << ',' << pos
                              << ',' << labels[j] << ',' << n << ',' << tokens << ',' << elapsed
                              << ',' << thread << '\n';
                }
            }
        }
        std::cout.flush();
    }

    void run(const std::string &key) {
        auto bytes = read_file<uint8_t>("/corpus/" + key);
        auto ids = read_file<uint32_t>("/corpus/" + name + "-" + key);
        require(ids.size() <= bytes.size());
        measure(key, -1, bytes.data(), bytes.size(), ids.data(), ids.size(), 30);
        if (key != "agent") {
            return;
        }
        std::ifstream offsets("/corpus/offsets");
        auto refs = read_file<uint32_t>("/corpus/" + name + "-sessions");
        size_t begin, end, index = 0;
        int session = 0;
        require(bool(offsets >> begin) && begin == 0);
        while (offsets >> end) {
            require(end > begin + 2 && end <= bytes.size() && index < refs.size());
            size_t k = refs[index++];
            require(k <= end - begin - 2 && index + k <= refs.size());
            measure("session", session++, bytes.data() + begin, end - begin - 2,
                    refs.data() + index, k, 6);
            index += k;
            begin = end;
        }
        require(index == refs.size() && begin == bytes.size() && session >= 100);
    }
};

int main() {
    cpu_set_t set;
    require(sched_getaffinity(0, sizeof(set), &set) == 0 && CPU_COUNT(&set) == 1);
    std::cout << "model,corpus,sample,trial,position,engine,bytes,tokens,wall_ns,cpu_ns\n";
    for (auto model : {"cl100k_base", "o200k_base"}) {
        Benchmark test(model);
        for (auto key : {"agent", "code", "pile", "crawl"}) {
            std::cerr << "Running " << model << " " << key << "\n";
            test.run(key);
        }
    }
}
