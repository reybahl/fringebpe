#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include "bpe.h"
#include <string.h>

typedef struct {
    PyObject_HEAD PyObject *image;
} Encoder;

// Only two exact immutable model images may reach the unchecked hot loop.
// Pay SHA-256 once on construction, outside the encode timing.
static PyObject *create(PyTypeObject *type, PyObject *args, PyObject *kw) {
    static char *names[] = {"image", NULL};
    PyObject *image;
    if (!PyArg_ParseTupleAndKeywords(args, kw, "S:Encoder", names, &image)) {
        return NULL;
    }
    if (!PyBytes_CheckExact(image)) {
        PyErr_SetString(PyExc_TypeError, "expected exact bytes");
        return NULL;
    }
    const uint16_t one = 1;
    if (!*(const unsigned char *)&one || ((uintptr_t)PyBytes_AS_STRING(image) & 7)) {
        PyErr_SetString(PyExc_RuntimeError, "requires little-endian aligned bytes");
        return NULL;
    }
    PyObject *h = PyImport_ImportModule("hashlib");
    if (!h) {
        return NULL;
    }
    PyObject *hash = PyObject_CallMethod(h, "sha256", "O", image);
    Py_DECREF(h);
    if (!hash) {
        return NULL;
    }
    PyObject *digest = PyObject_CallMethod(hash, "hexdigest", NULL);
    Py_DECREF(hash);
    if (!digest) {
        return NULL;
    }
    const char *d = PyUnicode_AsUTF8(digest);
    int valid =
        d && (!strcmp(d, "58cc0596477cca84651b239a613a07d782be36da0b0585a05d9294cdc0063f5c") ||
              !strcmp(d, "3fe1635636557bc0c6bab2d069d8390bdeabd819a238995b7957aa93a5853bb7"));
    Py_DECREF(digest);
    if (!valid) {
        if (!PyErr_Occurred()) {
            PyErr_SetString(PyExc_ValueError, "unknown TKB2 image");
        }
        return NULL;
    }
    Encoder *self = (Encoder *)type->tp_alloc(type, 0);
    if (self) {
        self->image = Py_NewRef(image);
    }
    return (PyObject *)self;
}

static void destroy(Encoder *self) {
    Py_DECREF(self->image);
    Py_TYPE(self)->tp_free((PyObject *)self);
}

static PyObject *run(Encoder *self, PyObject *text, unsigned allow, unsigned deny, int count) {
    if (!PyUnicode_Check(text)) {
        PyErr_SetString(PyExc_TypeError, "text must be str");
        return NULL;
    }
    Py_ssize_t n;
    const char *s = PyUnicode_AsUTF8AndSize(text, &n);
    if (!s) {
        return NULL;
    }
    if (!n) {
        return count ? PyLong_FromLong(0) : PyList_New(0);
    }
    if (!count && (size_t)n > SIZE_MAX / sizeof(uint32_t)) {
        return PyErr_NoMemory();
    }
    uint32_t *buf = count ? NULL : PyMem_Malloc((size_t)n * sizeof(*buf));
    if (!count && !buf) {
        return PyErr_NoMemory();
    }
    const char *model = PyBytes_AS_STRING(self->image);
    size_t k;
    // Keep these macros on their own lines. Both input owners are live
    // through this method call and the underlying byte strings are immutable.
    Py_BEGIN_ALLOW_THREADS
    k = tokenize(model, (const uint8_t *)s, (size_t)n, buf, allow, deny);
    Py_END_ALLOW_THREADS
    if (k == SIZE_MAX) {
        PyMem_Free(buf);
        PyErr_SetString(PyExc_ValueError, "disallowed special token");
        return NULL;
    }
    if (count) {
        return PyLong_FromSize_t(k);
    }
    PyObject *ids = PyList_New((Py_ssize_t)k);
    if (ids) {
        for (size_t i = 0; i < k; i++) {
            PyObject *id = PyLong_FromUnsignedLong(buf[i]);
            if (!id) {
                Py_CLEAR(ids);
                break;
            }
            PyList_SET_ITEM(ids, (Py_ssize_t)i, id);
        }
    }
    PyMem_Free(buf);
    return ids;
}

static PyObject *ordinary(Encoder *self, PyObject *text) {
    return run(self, text, 0, 0, 0);
}

static PyObject *count(Encoder *self, PyObject *text) {
    return run(self, text, 0, 0, 1);
}

static PyObject *special(Encoder *self, PyObject *args) {
    PyObject *text;
    int a, d;
    if (!PyArg_ParseTuple(args, "Oii:encode_masks", &text, &a, &d)) {
        return NULL;
    }
    if (a < 0 || a > 31 || d < 0 || d > 31) {
        PyErr_SetString(PyExc_ValueError, "invalid special mask");
        return NULL;
    }
    return run(self, text, (unsigned)a, (unsigned)d, 0);
}

PyDoc_STRVAR(ordinary_doc, "encode_ordinary(text, /)\n--\n\n"
                           "Return a fresh list of integer token IDs for a Unicode string.\n"
                           "All special-token markers are treated as ordinary text.");
PyDoc_STRVAR(count_doc, "count_ordinary(text, /)\n--\n\n"
                        "Return the number of ordinary tokens without allocating an output list.");
PyDoc_STRVAR(mask_doc, "encode_masks(text, allow, deny, /)\n--\n\n"
                       "Encode text with two integer masks. Bits 0 to 4 select endoftext,\n"
                       "endofprompt, fim_prefix, fim_middle and fim_suffix respectively.\n"
                       "Only bits 0 and 1 apply to o200k_base. A denied marker raises\n"
                       "ValueError even if the same marker is also allowed.");

static PyMethodDef methods[] = {{"encode_ordinary", (PyCFunction)ordinary, METH_O, ordinary_doc},
                                {"count_ordinary", (PyCFunction)count, METH_O, count_doc},
                                {"encode_masks", (PyCFunction)special, METH_VARARGS, mask_doc},
                                {NULL, NULL, 0, NULL}};
// clang-format off
static PyTypeObject EncoderType = {
    PyVarObject_HEAD_INIT(NULL, 0)
    .tp_name = "fringebpe.Encoder",
    .tp_doc = "Encoder(image)\n\nLoad one of the supported immutable TKB2 images from bytes.",
    .tp_basicsize = sizeof(Encoder),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_new = create,
    .tp_dealloc = (destructor)destroy,
    .tp_methods = methods,
};
// clang-format on

// The source-tree Makefile builds the extension directly. Installed wheels
// place the same type under the package's private native module.
#ifdef FRINGEBPE_PACKAGE
#define FRINGE_MODULE_NAME "fringebpe._core"
#define FRINGE_INIT PyInit__core
#else
#define FRINGE_MODULE_NAME "fringebpe"
#define FRINGE_INIT PyInit_fringebpe
#endif

static struct PyModuleDef module = {PyModuleDef_HEAD_INIT, .m_name = FRINGE_MODULE_NAME,
                                    .m_size = -1};

PyMODINIT_FUNC FRINGE_INIT(void) {
    if (PyType_Ready(&EncoderType) < 0) {
        return NULL;
    }
    PyObject *m = PyModule_Create(&module);
    if (m && PyModule_AddObjectRef(m, "Encoder", (PyObject *)&EncoderType) < 0) {
        Py_CLEAR(m);
    }
    return m;
}
