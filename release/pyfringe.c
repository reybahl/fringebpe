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

static PyMethodDef methods[] = {
    {"encode_ordinary", (PyCFunction)ordinary, METH_O, "Encode str as a fresh list of ints."},
    {"count_ordinary", (PyCFunction)count, METH_O, "Count ordinary tokens."},
    {"encode_masks", (PyCFunction)special, METH_VARARGS,
     "Encode str with allow and deny masks from bpe.h."},
    {NULL, NULL, 0, NULL}};
// clang-format off
static PyTypeObject EncoderType = {
    PyVarObject_HEAD_INIT(NULL, 0)
    .tp_name = "fringebpe.Encoder",
    .tp_basicsize = sizeof(Encoder),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_new = create,
    .tp_dealloc = (destructor)destroy,
    .tp_methods = methods,
};
// clang-format on

static struct PyModuleDef module = {PyModuleDef_HEAD_INIT, .m_name = "fringebpe", .m_size = -1};

PyMODINIT_FUNC PyInit_fringebpe(void) {
    if (PyType_Ready(&EncoderType) < 0) {
        return NULL;
    }
    PyObject *m = PyModule_Create(&module);
    if (m && PyModule_AddObjectRef(m, "Encoder", (PyObject *)&EncoderType) < 0) {
        Py_CLEAR(m);
    }
    return m;
}
