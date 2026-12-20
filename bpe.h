#ifndef BPE_LAB_H
#define BPE_LAB_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Use a trusted, 8-byte-aligned little-endian TKB2 image (see models.sha256).
   The caller keeps every buffer alive throughout the call. No ownership transfers.
   Provide valid UTF-8, len <= PTRDIFF_MAX. Empty input may have a NULL pointer.
   Supply len uint32_t output slots or NULL for count. Never alias buffers.
   Special bits 0..4: endoftext, endofprompt, fim_prefix, fim_middle, fim_suffix.
   For o200k only bits 0 and 1 apply. Deny takes precedence. SIZE_MAX = denied. */
size_t tokenize(const void *image, const uint8_t *input, size_t len, uint32_t *out, uint32_t allow,
                uint32_t deny);

static inline size_t count_tokens(const void *image, const uint8_t *input, size_t len,
                                  uint32_t allow, uint32_t deny) {
    return tokenize(image, input, len, NULL, allow, deny);
}

/* The byte at the returned offset must survive subsequent edits. */
size_t stable_cut(const uint8_t *input, size_t len);
/* Supply the old uncommitted tail plus new bytes. On success, *cut is the
   number of reusable bytes, *committed their token count. Both pointers are required. */
size_t advance(const void *image, const uint8_t *input, size_t len, uint32_t allow, uint32_t deny,
               size_t *cut, size_t *committed);
/* A single BPE piece bypasses the UTF-8 scanner and accepts arbitrary bytes. */
size_t raw_piece(const void *image, const uint8_t *input, size_t len, uint32_t *out);
/* Returns zero for conflicting pairs, special tokens and out-of-range IDs. */
int pair_ok(const void *image, uint32_t a, uint32_t b);
#ifdef __cplusplus
}
#endif
#endif
