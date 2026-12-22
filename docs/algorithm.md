# How FringeBPE encodes text

The [C encoder](../bpe.c) splits valid UTF-8 input into pieces using the rules for the chosen encoding. For each piece it tries the longest available vocabulary tokens, checks the proposed boundaries and repairs a failed guess by working backward from the end of the piece.

The [model compiler](../generate.py) precomputes which pairs of neighboring tokens conflict. This document describes how to build that index and why the runtime can trust it. See [related work](related-work.md) for the underlying results.

## 1. Why a pair check suffices

Work within one ordinary regex piece. Tokens are nonempty byte strings. Rank is unique and smaller wins, with leftmost tie breaking. [study.py](../study.py) reconstructs the isolated last merge for every token, starting with single bytes and greedily merging until two parts remain. It asserts every proper internal merge has a lower rank than its enclosing token and that all 256 bytes are leaves. This is a required property of **these** vocabularies. It is unsafe to assume it for arbitrary imported rank tables.

**Restriction lemma.** If no selected merge has crossed either endpoint of an interval, the selected merges inside it form a prefix of the isolated history. Outside work can delay an internal choice, but it cannot change its internal minimum or relative left-to-right order. Apply this at the moment a token is formed. Its history must be its isolated canonical tree. It follows that the byte-string merge in tiktoken always uses the canonical children when actually selected. Also, each newly selectable *winning* enclosing merge is later than its children. This justifies rank-order replay, including the whole-piece vocabulary shortcut.

**Adjacency lemma.** A proposed partition into vocabulary tokens is correct iff every adjacent pair survives when encoded in isolation. For necessity, restrict the full history to that pair. For sufficiency, assume a first merge across any proposed cut. Until that point both incident trees follow their isolated histories. The same competing merge would win in the isolated pair because all other internal candidates there also existed in the global choice. That contradicts survival. If no cut is crossed, each isolated token finishes. Empty and single-token partitions are trivial.

**A useful corollary.** For arbitrary raw byte strings A and B within one piece, the encodings concatenate iff one side is empty or the last ID of E(A) is compatible with the first ID of E(B). Equality of final token *counts* alone proves nothing about a seam.

## 2. One rectangle per merge

Let a merge of rank r have canonical children (u,v). Build two forests on the same token IDs.

* In X the parent of each composite token is its right child. Descendants of u are tokens whose right fringe contains u.
* In Y the parent is its left child. Descendants of v expose v on their left fringe.

A cross-cut merge at rank r can consume u from A exactly when A is u itself, or the next node above u in A's canonical tree has rank **strictly greater** than r. A same-rank internal left merge would start earlier and win. On the B side v survives when its next enclosing rank is **greater than or equal** to r. A tied right merge starts later and loses. Both children have already formed by the rank check. Each forest edge farther down the descendant path increases in rank.

Sort the forest children of every node by **decreasing** rank and assign preorder numbers. The permitted endpoints are the node and a prefix of its child subtrees, hence one half-open interval. The product is one rectangle for r. The union of those rectangles is **exactly** the set of incompatible pairs. A first crossing witnesses membership. Conversely, membership implies a crossing at that rank if no earlier crossing has happened. An earlier crossing already invalidates the pair.

For example, in `aaa`, both pairs have the same rank. The leftmost pair wins. The proposed split `a | aa` therefore fails and `aa | a` survives that particular rule.

![Self-merge tie in a five-token vocabulary](../release/rectangle.svg)

[geometry.py](../geometry.py) computes endpoints by accumulating subtree sizes in descending rank. It collapses coordinates between consecutive rectangle edges and interns identical union rows. [generate.py](../generate.py) shares identical 64-bit masks, groups of 16 masks, and groups of 16 such groups. A row stores four top indices. No fingerprint or probabilistic acceptance occurs.

| Quantity | cl100k | o200k |
|---|---:|---:|
| Vocabulary / rectangles | 100,256 / 100,000 | 199,998 / 199,742 |
| X intervals before row sharing | 32,906 | 69,409 |
| Distinct rows / Y intervals | 27,889 / 24,420 | 58,866 / 51,008 |
| Distinct 64-bit masks | 21,581 | 38,487 |
| Predicate tables, bytes excluding token metadata | 3,144,024 | 8,492,760 |
| Raw one-bit matrix, bytes rounded up | 1,256,408,192 | 4,999,900,001 |

The geometry itself has O(V) rectangles. A sweep with a persistent segment tree and range-add point-query gives O(V log V) build space/time and O(log V) queries if generalizing. The shipped offline builder instead expands rectangle rows and interns a bounded 16-bit column space. It can use quadratic space and O(V² log V) time on other dictionaries. The fixed-depth query is specific to the verified widths. A compiler for more models must reject width overflow or widen the image.

## 3. The hot loop

The trie returns the longest terminal prefix and its byte length. Every terminal links to its next shorter terminal prefix. Validating only a greedy parse is insufficient. On **both** dictionaries, abcde greedily gives abcd | e but the correct answer is abc | de.

~~~text
piece(s, out):
    if homogeneous and length >= 512:
        try the repetition certificate below
    greedily walk left to right, validating each join
    if every join survives: return number emitted
    discard speculative result and restart from the right
    for i from n-1 down to 0:
        a = longest_terminal(s[i:])
        loop:
            j = i + length[a]
            if j == n or compatible(a, ring[j mod 128].first):
                k = 1 if j == n else 1 + ring[j mod 128].count
                ring[i mod 128] = (k, a)
                if out: out[i] = a
                break
            a = shorter[a]
    if out: compact choices forward following token lengths
    return ring[0].count

compatible(a,b):
    x = token[a].row
    y = token[b].col
    t = top[4*x + (y >> 14)]
    h = hi[16*t + ((y >> 10) & 15)]
    m = mid[16*h + ((y >> 6) & 15)]
    return ((mask[m] >> (y & 63)) & 1) == 0
~~~

**Proof.** At i the true first token of the suffix must be a terminal prefix. Its remaining suffix is canonical by the restriction lemma. By induction that suffix is already in the ring and its first token passes the pair check. Any passing candidate is correct by the adjacency lemma. The 128-byte maximum token length was measured on both complete vocabularies. A length-128 candidate reads its slot before overwriting it. Forward compaction is safe because the kth selected start is at least k. The result uses at most n caller slots, including scratch.

Let L be the longest token and D the maximum number of terminal prefixes along one path. The speculative pass costs at most O(nL). The restart costs O(n(L+D)) and happens at most once per piece. Thus worst case is **strictly linear in bytes for these fixed tables**, with D ≤ L = 128. The constant depends on the vocabulary. Counting uses a 128-entry ring, 2,048 bytes on the tested LP64 ABI, plus scalars and no heap. An isolated raw one-byte run is checked by memcmp on adjacent ranges. Reading arbitrary fresh input is Ω(n), even for count, since a changed byte can change the answer.

Aho–Corasick can enumerate suffix candidates in O(n+z) with z ≤ nD, and a reversed scan gives the same recurrence. It adds failure-link traffic. Unchecked leftmost-longest is wrong. Backtracking needs dead-position memoization or another bound. The one restart avoids an input-sized visited bitmap. Caching chunks is safe with exact input and state equality or the seam theorem below. A hash alone is insufficient.

**Runs.** For byte c, take a candidate token t from the first result on 1,024 copies, let d be its length, q = floor((n−256)/d), and encode the remaining 256 to 383 bytes exactly. Accept q copies only after checking (t,t) and (t,first(tail)). This is a proof by adjacency, independent of the heuristic used to pick t. Failure falls back. A 4,096-hyphen piece emits 64 copies of a 64-byte token in both vocabularies, despite available hyphen tokens of 96 and 112 bytes. A longest-run shortcut fails. A generalization can verify a repeated multi-token motif, its wrap and its two exterior seams. It still needs to establish byte equality and scanner boundaries.

## 4. Exact scanner without a regex engine

The normative [patterns and special IDs](https://github.com/openai/tiktoken/blob/79dc2c0533685b893616c78160b5d9e40876e724/tiktoken_ext/openai_public.py) and [merge implementation](https://github.com/openai/tiktoken/blob/79dc2c0533685b893616c78160b5d9e40876e724/src/lib.rs) are pinned. All comparisons target successful reference calls on valid UTF-8. There is no normalization. No byte offset may split a UTF-8 scalar in the scanner. BPE itself can emit IDs ending inside a scalar.

**Categories.** With Unicode 16.0, 4,352 page indices of 2 bytes select one of 140 shared pages of 256 flag bytes each. The ASCII page is first. The flags are L, N, White_Space, U, D and CR-or-LF. U is Lu, Lt, Lm, Lo or M. D is Ll, Lm, Lo or M. Crucially a mark is eligible for both letter runs while also satisfying the optional non-L, non-N, non-newline prefix. Number includes categories beyond decimal digits. White_Space includes U+0085 and excludes U+001C. Rebuilding from an arbitrary host Unicode version changes semantics.

**Priorities and proof.** All arms are regular. Ordered greedy captures require knowing the winning endpoint. The C scanner implements a deterministic prioritized scanner with a constant number of byte offsets and bounded rescans, using the following reductions.

1. A number at piece start can only take the one-to-three-number arm. cl tries apostrophe contractions before words. o attaches them only after its winning word. Honor Unicode simple case folding, including long s U+017F, ASCII apostrophe only. No word-boundary test follows a contraction.
2. cl consumes at most one eligible prefix then the maximal L run. For o, try `U*D+` with prefix consumed first, then unconsumed, **before** trying `U+D*` in the same prefix order. Scan the maximal U run, retaining the endpoint of its last U∩D scalar. If D can continue, consume its maximal run. Otherwise greedy retreat can succeed only at that last overlap. The suffix after it consists entirely of U-only scalars, so that offset is the precise winning endpoint. With no overlap the arm fails. The second arm needs a nonempty U run and may have an empty D run. Save its candidate during the first scan. For example, `中AV` splits after `中` and `中AVa` can form one word. No stack of earlier alternatives is needed.
3. Punctuation accepts an optional literal ASCII space, a nonempty run outside whitespace, L and N, then CR/LF for cl or CR/LF/slash for o. Prefix-word priority is essential for e.g. an underscore followed by a letter.
4. Scan the remaining maximal whitespace run and retain the last newline end and final scalar start. At the end of an ordinary span, cl's possessive whitespace plus end anchor wins the whole run. Otherwise the newline arm, when present, wins through the last CR or LF. In o the newline arm precedes the end-of-run decision even at EOF. Without a newline, take all at EOF. Before a nonspace the negative lookahead fails after the last space and succeeds exactly one scalar earlier if at least two were present. With one scalar the fallback takes it. Whitespace following a chosen newline is inspected only a constant number of times. Likewise the U-only tail left by a word is consumed on the next word scan. The total is O(n).
5. Resolve registered literals before scanning ordinary spans. Denied matches return SIZE_MAX and invalidate any writes. Allowed matches delimit independent spans with their own EOF handling. Unselected literals remain ordinary. The registered literals have no interior '<' so overlapping special matches create no ambiguity. An append retains any unfinished special prefix or replays from a safe cut.

A finite lookahead in **bytes** does not suffice for immediate irrevocable piece decisions. Append a lowercase letter after an arbitrary run of uppercase letters following a Lo scalar. The first o word can change. Similarly extend a cl newline plus arbitrarily many spaces with one nonspace. A tagged scanner with delayed endpoints or replay handles this. These examples concern lexer boundaries. They do not by themselves prove that particular IDs change.

**Vectorization.** The implemented fast path checks 16 NEON or 32 AVX2 bytes at a time, entering only when the full block is in bounds. Fold with OR 32 for cl letters, subtract the ASCII base modulo 256, and accept only if all unsigned results are below 26. Non-ASCII forces scalar classification. The AVX2 code tests unsigned saturated subtract by 25 for zero. AVX-512BW could use a 64-bit comparison mask and trailing-zero count to jump to the first exception. The current encoder has no AVX-512-specific path. Computed goto is a compiler extension. Strict C11 permits a class-indexed transition table or switch. Here predictable runs and explicit endpoint variables avoid a transition-table load on every scalar. The scalar ablation argues against assuming vector setup pays on short pieces.

## 5. Binary image and cache cost

All model data is little-endian and immutable, with 128-byte section starts and 32-bit relative offsets. The [runtime](../bpe.c) and [header](../bpe.h) use natural alignment and size assertions. The two images are **6,913,280** and **15,327,232** bytes. They support tokenization and counting. A decoder could add V+1 offsets and a concatenated byte pool of 643,830 / 1,397,670 bytes.

~~~c
typedef struct {
    char magic[4];
    uint32_t version, bytes, vocab, o, root, rows;
    uint32_t trie, meta, top, hi, mid, masks, pages, classes, runs;
    uint8_t digest[32], reserved[32];
} Header;                                        // 128 B, align 4
typedef struct { uint32_t tag_base, best1; } Edge; // 8 B, align 4
typedef struct {
    uint16_t row, col;
    uint32_t shorter_len;
} Token;                                         // 8 B, align 4
typedef struct { size_t count; uint32_t id; } State; // 16 B LP64, 8 B wasm32
~~~

* Edge stores an 8-bit incoming byte and unique 24-bit child base. The other word has the inherited longest terminal ID plus one in the low 24 bits and its length above it. Zero marks an empty slot. At index base+c a matching byte proves parent identity because assigned bases are unique. A 65,536-entry, 512 KiB two-byte start table sits directly before metadata. A missing second transition returns a synthetic leaf for byte one. No input padding is required.
* Token holds exact row and column classes, a 24-bit shorter terminal and 8-bit length. Composite IDs need up to 18 bits, leaving room for a 128-byte length in this separate word. The root indices use 16 bytes per row. A hi group occupies 32 bytes for cl or 64 for o. A mid group takes 32 bytes and each mask 8. On a 64-byte line there are eight Edge or Token entries, four row roots or eight masks. Double those counts on 128-byte lines.
* A compatibility query needs two independent metadata reads followed by four dependent indexed reads. Worst case six separate cold lines. A successful whole-token walk skips the compatibility table. The tested M3 Pro reports 128-byte lines, 128 KiB performance-core L1D and 16 MiB shared performance-cluster L2. The o image nearly fills that L2 in isolation. A typical 32–48 KiB x86 L1D with a 0.5–2 MiB private L2 cannot hold the full predicate. The 2 KiB ring fits either. AVX width cannot remove serial cache misses. Batch independent pieces to hide latency only after measuring the extra buffering cost.
* For comparison, a 19-bit-slot-index open-addressing ablation packs two 18-bit IDs and an 18-bit result into one 64-bit slot, 4 MiB plus canonical splits. Robin Hood probing can shorten misses but still needs repeated fringe probes. An MPHF for known merges needs full-key verification on unknown pairs, plus a walk to test deeper conflicts. At 200K entries, 8-byte key/value payloads cost about 1.6 MB before the MPHF. It could win when the radix table spills out of cache. A flat 256-way 32-bit child array for 421,661 o trie nodes would take about 432 MB. Three-byte IDs save space but complicate aligned loads. The trie here stores terminal rank directly.

**Mapping.** The C API expects a trusted, aligned model image. Check the [published file hashes](../models.sha256) before use and keep the mapping alive for the duration of every call. The header's digest identifies the source vocabulary. The Python and JavaScript bindings also verify the full model image when loading it.

## 6. Counting and edit-aware reuse

Counting pushes each piece immediately into the accumulator. No array of spans, output IDs or heap nodes is allocated. On a successful greedy piece, skipping stores saves 4 bytes per emitted ID. During DP it also removes one scratch ID per input byte and compaction. If input traffic and compulsory output stores were the only bottleneck and the mean token size were b bytes, the ideal traffic ratio on the greedy path would be 1+4/b. This ignores write allocation, table traffic and dependency stalls. Python list creation is a separate cost.

**Exact splice condition.** For an ordinary piece after an edit, let P, M, S be token lists for candidate cached prefix, repaired middle and cached suffix. Require their bytes to concatenate to the new piece. Each list must be canonical for its own bytes. That is automatic for contiguous subsequences of an old canonical piece cut at token boundaries. Remove empty lists. The splice is correct **iff every newly adjacent pair across the joins passes compatible**. The adjacency lemma proves both directions. A deletion that empties M must test P against S. A failed join means enlarge the repaired span. Double outward to bound cumulative rescanning by a geometric series, up to the full piece. Locate cuts with cumulative byte and token counts in a rope for logarithmic lookup.

The outer scanner matters. Reuse unchanged complete pieces only after establishing that the new special/lexer pass still produces those cuts, or that two scanner states agree on the same remaining bytes, including pending literal, deferred offsets and EOF status. A hard piece boundary resets BPE. Do not require pair compatibility across such a boundary. An edit can split or combine pieces. No universal 128-byte overlap follows from maximum token size.

**Implemented append checkpoint.** [stable_cut and advance](../bpe.c) keep a committed prefix and replay the tail. They accept a cut just after an ASCII digit when the witness is ASCII and nondigit, or just after CR/LF when the witness is ASCII, nonwhitespace and not slash. No registered special can span a digit or newline. A digit must belong to the number arm, which ends before that witness. A newline can end only whitespace or punctuation and neither can continue across the given witness. Ending the prefix at that newline also gives the same whitespace endpoint under cl's EOF rule. These facts prove independent encoding on both sides and persistence under every append retaining the witness. Store the byte at the cut in the uncommitted tail. For an edit invalidating it, roll back to an earlier surviving checkpoint. The implementation exposes this conservative append operation and the pair check. General edit repair would require additional bookkeeping.

The cost of an append is proportional to the added bytes plus the replayed tail. In a long piece without a checkpoint, the tail can cover the whole input. Repeated updates can then take quadratic time in aggregate. See the [incremental counting measurements](../release/results/javascript/README.md#appending-to-a-growing-prompt).

## 7. Rebuilding the vocabulary images

Use Python 3.12 with the locked development tools. Run `release/prepare.sh` from the repository root to fetch the pinned reference inputs, including both OpenAI vocabulary files. Run `make tables` to rebuild the images and `shasum -a 256 -c models.sha256` to verify them. The build checks each vocabulary against tiktoken.

[Native tests](../tests/reference.c) reconstruct the byte vocabulary from the trie and replay ranked merges. [Differential tests](../check.py) compare IDs and counts against tiktoken. The [development checks](../README.md#development) cover both scanner variants and the language bindings.
