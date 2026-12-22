// Internal Node-API 8 binding. index.mjs owns and verifies the immutable
// model bytes. A wrapper retains the buffer while the JS encoder is alive.
#define NAPI_VERSION 8
#include <node_api.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../bpe.h"

typedef struct {
    napi_ref owner;
    const void *image;
    uint8_t *text;
    size_t capacity;
    uint32_t *ids;
    size_t slots;
} Encoder;

static const napi_type_tag tag = {UINT64_C(0x714f706372696e67), UINT64_C(0x66ce622d95573ddd)};

enum Operation { IDS, COUNT, INTO, APPEND };

static napi_value fail(napi_env env, const char *msg) {
    bool pending = false;
    napi_is_exception_pending(env, &pending);
    if (!pending) {
        napi_throw_error(env, NULL, msg);
    }
    return NULL;
}

#define CHECK(call)                                                                                \
    do {                                                                                           \
        if ((call) != napi_ok)                                                                     \
            return fail(env, #call);                                                               \
    } while (0)

static void finalize(napi_env env, void *data, void *hint) {
    (void)hint;
    Encoder *e = data;
    napi_delete_reference(env, e->owner);
    free(e->text);
    free(e->ids);
    free(e);
}

// UTF-16 length is cheap to query. Reserve the worst case of three UTF-8
// bytes per code unit, plus the terminator Node writes. Pass the actual
// byte count to the core, so embedded zero bytes survive conversion.
static int input(napi_env env, Encoder *e, napi_value text, size_t *n) {
    size_t units = 0;
    if (napi_get_value_string_utf16(env, text, NULL, 0, &units) != napi_ok) {
        napi_throw_type_error(env, NULL, "expected a string");
        return 0;
    }
    if (units > (SIZE_MAX - 1) / 3) {
        napi_throw_range_error(env, NULL, "text is too long");
        return 0;
    }
    const size_t bytes = units * 3 + 1;
    if (bytes > e->capacity) {
        uint8_t *buf = realloc(e->text, bytes);
        if (!buf) {
            fail(env, "cannot allocate UTF-8 scratch");
            return 0;
        }
        e->text = buf;
        e->capacity = bytes;
    }
    if (napi_get_value_string_utf8(env, text, (char *)e->text, e->capacity, n) != napi_ok) {
        fail(env, "cannot encode text as UTF-8");
        return 0;
    }
    return 1;
}

static napi_value number(napi_env env, size_t n) {
    napi_value out;
    CHECK(napi_create_double(env, (double)n, &out));
    return out;
}

static napi_value checkpoint(napi_env env, Encoder *e, size_t n, uint32_t allow, uint32_t deny) {
    size_t cut, committed;
    size_t total = advance(e->image, e->text, n, allow, deny, &cut, &committed);
    if (total == SIZE_MAX) {
        return fail(env, "disallowed special token");
    }
    napi_value result, tail;
    CHECK(napi_create_array_with_length(env, 3, &result));
    CHECK(napi_create_string_utf8(env, (const char *)e->text + cut, n - cut, &tail));
    CHECK(napi_set_element(env, result, 0, number(env, total)));
    CHECK(napi_set_element(env, result, 1, number(env, committed)));
    CHECK(napi_set_element(env, result, 2, tail));
    return result;
}

static napi_value execute(napi_env env, napi_callback_info info) {
    napi_value args[4], self;
    size_t argc = 4;
    void *data;
    CHECK(napi_get_cb_info(env, info, &argc, args, &self, &data));
    enum Operation op = (enum Operation)(uintptr_t)data;
    bool valid = false;
    CHECK(napi_check_object_type_tag(env, self, &tag, &valid));
    if (!valid || argc < 3 || (op == INTO && argc != 4)) {
        return fail(env, "invalid encoder call");
    }
    Encoder *e;
    CHECK(napi_unwrap(env, self, (void **)&e));
    uint32_t allow, deny;
    CHECK(napi_get_value_uint32(env, args[1], &allow));
    CHECK(napi_get_value_uint32(env, args[2], &deny));
    size_t n;
    if (!input(env, e, args[0], &n)) {
        return NULL;
    }
    if (op == APPEND) {
        return checkpoint(env, e, n, allow, deny);
    }
    uint32_t *out = NULL;
    if (op == INTO) {
        napi_typedarray_type type;
        size_t slots;
        void *storage;
        CHECK(napi_get_typedarray_info(env, args[3], &type, &slots, &storage, NULL, NULL));
        if (type != napi_uint32_array || slots < n) {
            napi_throw_range_error(env, NULL, "need a Uint32Array slot per UTF-8 byte");
            return NULL;
        }
        out = storage;
    } else if (op == IDS) {
        if (n > SIZE_MAX / sizeof(uint32_t)) {
            return fail(env, "output too large");
        }
        if (n > e->slots) {
            uint32_t *next = realloc(e->ids, n * sizeof(uint32_t));
            if (!next) {
                return fail(env, "cannot allocate ID scratch");
            }
            e->ids = next;
            e->slots = n;
        }
        out = e->ids;
    }

    size_t count = tokenize(e->image, e->text, n, out, allow, deny);
    if (count == SIZE_MAX) {
        return fail(env, "disallowed special token");
    }
    if (op != IDS) {
        return number(env, count);
    }
    // Never expose reusable memory, unused scratch slots, or an external
    // ArrayBuffer. The caller can safely retain results across further calls.
    napi_value buffer, view;
    void *dest;
    const size_t bytes = count * sizeof(uint32_t);
    CHECK(napi_create_arraybuffer(env, bytes, &dest, &buffer));
    if (bytes) {
        memcpy(dest, out, bytes);
    }
    CHECK(napi_create_typedarray(env, napi_uint32_array, count, buffer, 0, &view));
    return view;
}

static napi_value bind_image(napi_env env, napi_callback_info info) {
    size_t argc = 1, bytes;
    napi_value model, self;
    CHECK(napi_get_cb_info(env, info, &argc, &model, NULL, NULL));
    if (argc != 1) {
        return fail(env, "expected a verified model buffer");
    }
    void *image;
    CHECK(napi_get_buffer_info(env, model, &image, &bytes));
    if (!image || ((uintptr_t)image & 7) || bytes < 128 || memcmp(image, "TKB2", 4) ||
        ((const uint32_t *)image)[2] != bytes) {
        return fail(env, "invalid TKB2 buffer");
    }
    CHECK(napi_create_object(env, &self));
    CHECK(napi_type_tag_object(env, self, &tag));
    const napi_property_descriptor methods[] = {
        {"ids", NULL, execute, NULL, NULL, NULL, napi_default, (void *)IDS},
        {"count", NULL, execute, NULL, NULL, NULL, napi_default, (void *)COUNT},
        {"into", NULL, execute, NULL, NULL, NULL, napi_default, (void *)INTO},
        {"checkpoint", NULL, execute, NULL, NULL, NULL, napi_default, (void *)APPEND}};
    CHECK(napi_define_properties(env, self, sizeof methods / sizeof methods[0], methods));
    Encoder *e = calloc(1, sizeof(*e));
    if (!e) {
        return fail(env, "cannot allocate encoder");
    }
    e->image = image;
    if (napi_create_reference(env, model, 1, &e->owner) != napi_ok) {
        free(e);
        return fail(env, "cannot retain model bytes");
    }
    if (napi_wrap(env, self, e, finalize, NULL, NULL) != napi_ok) {
        finalize(env, e, NULL);
        return fail(env, "cannot attach encoder");
    }
    return self;
}

NAPI_MODULE_INIT() {
    napi_value load;
    CHECK(napi_create_function(env, "bindImage", NAPI_AUTO_LENGTH, bind_image, NULL, &load));
    CHECK(napi_set_named_property(env, exports, "bindImage", load));
    return exports;
}
