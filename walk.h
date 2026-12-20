// Benchmark ablation. One immutable model per process at a time.
enum { SLOTS = 1 << 19 };

static uint64_t dict[SLOTS];
static u32 child[200000][2];

static inline unsigned bucket(uint64_t key) {
    return (unsigned)((key * UINT64_C(11400714819323198485)) >> (64 - 19));
}

void set_walk(const u32 *pairs, u32 n) {
    memset(dict, 0, sizeof dict);
    memcpy(child, pairs, 8 * n);
    for (u32 i = 256; i < n; i++) {
        uint64_t key = ((uint64_t)child[i][0] << 18) | child[i][1];
        unsigned h = bucket(key);
        while (dict[h]) {
            h = (h + 1) & (SLOTS - 1);
        }
        dict[h] = (key << 18) | i;
    }
}

static inline int compatible(Model m, u32 a, u32 b) {
    (void)m;
    u32 limit = UINT32_MAX;
    for (;;) {
        uint64_t key = ((uint64_t)a << 18) | b;
        for (unsigned h = bucket(key); dict[h]; h = (h + 1) & (SLOTS - 1)) {
            if ((dict[h] >> 18) == key) {
                if ((dict[h] & 0x3ffff) < limit) {
                    return 0;
                }
                break;
            }
        }
        if (a < 256 && b < 256) {
            return 1;
        }
        if (a > b) {
            limit = a;
            a = child[a][1];
        } else {
            limit = b + 1;
            b = child[b][0];
        }
    }
}
