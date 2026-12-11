#define _POSIX_C_SOURCE 200809L   /* strdup — 전 .c 공통 규약 */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

/* Go any 대응 값. 참조 계수(refs)로 수명을 관리하고 만든 뒤에는 바꾸지 않는다.
   nil 싱글턴은 refs == 0(정적)이라 retain/release가 아무것도 하지 않는다. */
struct toulmin_value {
    toulmin_value_kind kind;
    size_t             refs;
    union {
        bool    b;
        int64_t i;
        double  f;
        struct { char *p; size_t n; } s;        /* STRING·BYTES (NUL 종료로 보관) */
        struct { toulmin_value **items; size_t n, cap; } list;
        struct { char **keys; toulmin_value **vals; size_t n, cap; } map;
        struct { char **path; size_t n; } ref;
        toulmin_error *err;
        struct { const char *type; void *data; void (*dtor)(void *); } ptr;
    } u;
};

static toulmin_value toulmin__nil_singleton = { TOULMIN_VALUE_NIL, 0, { .b = false } };

static toulmin_value *toulmin__value_new(toulmin_value_kind k) {
    toulmin_value *v = calloc(1, sizeof *v);
    if (!v) return NULL;
    v->kind = k;
    v->refs = 1;
    return v;
}

toulmin_value *toulmin_value_nil(void) { return &toulmin__nil_singleton; }

toulmin_value *toulmin_value_bool(bool b) {
    toulmin_value *v = toulmin__value_new(TOULMIN_VALUE_BOOL);
    if (v) v->u.b = b;
    return v;
}

toulmin_value *toulmin_value_int(int64_t i) {
    toulmin_value *v = toulmin__value_new(TOULMIN_VALUE_INT);
    if (v) v->u.i = i;
    return v;
}

toulmin_value *toulmin_value_float(double f) {
    toulmin_value *v = toulmin__value_new(TOULMIN_VALUE_FLOAT);
    if (v) v->u.f = f;
    return v;
}

static toulmin_value *toulmin__value_buf(toulmin_value_kind k, const void *p, size_t n) {
    toulmin_value *v = toulmin__value_new(k);
    if (!v) return NULL;
    v->u.s.p = malloc(n + 1);
    if (!v->u.s.p) { free(v); return NULL; }
    if (n) memcpy(v->u.s.p, p, n);
    v->u.s.p[n] = '\0';
    v->u.s.n = n;
    return v;
}

toulmin_value *toulmin_value_string(const char *s) {
    if (!s) s = "";
    return toulmin__value_buf(TOULMIN_VALUE_STRING, s, strlen(s));
}

toulmin_value *toulmin_value_string_n(const char *s, size_t n) {
    return toulmin__value_buf(TOULMIN_VALUE_STRING, s ? s : "", s ? n : 0);
}

toulmin_value *toulmin_value_bytes(const void *p, size_t n) {
    return toulmin__value_buf(TOULMIN_VALUE_BYTES, p, p ? n : 0);
}

toulmin_value *toulmin_value_time(int64_t unix_nano) {
    toulmin_value *v = toulmin__value_new(TOULMIN_VALUE_TIME);
    if (v) v->u.i = unix_nano;
    return v;
}

toulmin_value *toulmin_value_list(void) { return toulmin__value_new(TOULMIN_VALUE_LIST); }
toulmin_value *toulmin_value_map(void)  { return toulmin__value_new(TOULMIN_VALUE_MAP); }

toulmin_value *toulmin_value_ref(const char *const *path, size_t n) {
    toulmin_value *v = toulmin__value_new(TOULMIN_VALUE_REF);
    if (!v) return NULL;
    if (n) {
        v->u.ref.path = calloc(n, sizeof *v->u.ref.path);
        if (!v->u.ref.path) { free(v); return NULL; }
        for (size_t i = 0; i < n; i++) {
            v->u.ref.path[i] = strdup(path[i] ? path[i] : "");
            v->u.ref.n = i + 1;
            if (!v->u.ref.path[i]) { toulmin_value_release(v); return NULL; }
        }
    }
    return v;
}

toulmin_value *toulmin_value_error(toulmin_error *e) {
    toulmin_value *v = toulmin__value_new(TOULMIN_VALUE_ERROR);
    if (!v) { toulmin_error_free(e); return NULL; }
    v->u.err = e;
    return v;
}

toulmin_value *toulmin_value_ptr(const char *type, void *data, void (*dtor)(void *)) {
    toulmin_value *v = toulmin__value_new(TOULMIN_VALUE_PTR);
    if (!v) { if (dtor) dtor(data); return NULL; }
    v->u.ptr.type = type;
    v->u.ptr.data = data;
    v->u.ptr.dtor = dtor;
    return v;
}

toulmin_status toulmin_value_list_append(toulmin_value *list, toulmin_value *item) {
    if (!list || list->kind != TOULMIN_VALUE_LIST) { toulmin_value_release(item); return TOULMIN_ERR_INVALID_ARG; }
    if (list->u.list.n == list->u.list.cap) {
        size_t nc = list->u.list.cap ? list->u.list.cap * 2 : 4;
        toulmin_value **g = realloc(list->u.list.items, nc * sizeof *g);
        if (!g) { toulmin_value_release(item); return TOULMIN_ERR_NOMEM; }
        list->u.list.items = g;
        list->u.list.cap = nc;
    }
    list->u.list.items[list->u.list.n++] = item;
    return TOULMIN_OK;
}

toulmin_status toulmin_value_map_set(toulmin_value *map, const char *key, toulmin_value *v) {
    if (!map || map->kind != TOULMIN_VALUE_MAP || !key) { toulmin_value_release(v); return TOULMIN_ERR_INVALID_ARG; }
    for (size_t i = 0; i < map->u.map.n; i++) {
        if (strcmp(map->u.map.keys[i], key) == 0) {
            toulmin_value_release(map->u.map.vals[i]);
            map->u.map.vals[i] = v;
            return TOULMIN_OK;
        }
    }
    if (map->u.map.n == map->u.map.cap) {
        size_t nc = map->u.map.cap ? map->u.map.cap * 2 : 4;
        char **gk = realloc(map->u.map.keys, nc * sizeof *gk);
        if (!gk) { toulmin_value_release(v); return TOULMIN_ERR_NOMEM; }
        map->u.map.keys = gk;
        toulmin_value **gv = realloc(map->u.map.vals, nc * sizeof *gv);
        if (!gv) { toulmin_value_release(v); return TOULMIN_ERR_NOMEM; }
        map->u.map.vals = gv;
        map->u.map.cap = nc;
    }
    char *k = strdup(key);
    if (!k) { toulmin_value_release(v); return TOULMIN_ERR_NOMEM; }
    map->u.map.keys[map->u.map.n] = k;
    map->u.map.vals[map->u.map.n] = v;
    map->u.map.n++;
    return TOULMIN_OK;
}

toulmin_value *toulmin_value_retain(toulmin_value *v) {
    if (v && v->refs) v->refs++;
    return v;
}

void toulmin_value_release(void *p) {
    toulmin_value *v = p;
    if (!v || v->refs == 0) return;      /* NULL·정적 nil */
    if (--v->refs) return;
    switch (v->kind) {
    case TOULMIN_VALUE_STRING:
    case TOULMIN_VALUE_BYTES:
        free(v->u.s.p);
        break;
    case TOULMIN_VALUE_LIST:
        for (size_t i = 0; i < v->u.list.n; i++) toulmin_value_release(v->u.list.items[i]);
        free(v->u.list.items);
        break;
    case TOULMIN_VALUE_MAP:
        for (size_t i = 0; i < v->u.map.n; i++) {
            free(v->u.map.keys[i]);
            toulmin_value_release(v->u.map.vals[i]);
        }
        free(v->u.map.keys);
        free(v->u.map.vals);
        break;
    case TOULMIN_VALUE_REF:
        for (size_t i = 0; i < v->u.ref.n; i++) free(v->u.ref.path[i]);
        free(v->u.ref.path);
        break;
    case TOULMIN_VALUE_ERROR:
        toulmin_error_free(v->u.err);
        break;
    case TOULMIN_VALUE_PTR:
        if (v->u.ptr.dtor) v->u.ptr.dtor(v->u.ptr.data);
        break;
    default:
        break;
    }
    free(v);
}

toulmin_value_kind toulmin_value_kind_of(const toulmin_value *v) {
    return v ? v->kind : TOULMIN_VALUE_NIL;
}

bool toulmin_value_is_nil(const toulmin_value *v) {
    return toulmin_value_kind_of(v) == TOULMIN_VALUE_NIL;
}

bool toulmin_value_as_bool(const toulmin_value *v) {
    return v && v->kind == TOULMIN_VALUE_BOOL && v->u.b;
}

int64_t toulmin_value_as_int(const toulmin_value *v) {
    return (v && v->kind == TOULMIN_VALUE_INT) ? v->u.i : 0;
}

double toulmin_value_as_float(const toulmin_value *v) {
    return (v && v->kind == TOULMIN_VALUE_FLOAT) ? v->u.f : 0.0;
}

const char *toulmin_value_as_string(const toulmin_value *v, size_t *out_len) {
    if (!v || v->kind != TOULMIN_VALUE_STRING) { if (out_len) *out_len = 0; return NULL; }
    if (out_len) *out_len = v->u.s.n;
    return v->u.s.p;
}

const void *toulmin_value_as_bytes(const toulmin_value *v, size_t *out_len) {
    if (!v || v->kind != TOULMIN_VALUE_BYTES) { if (out_len) *out_len = 0; return NULL; }
    if (out_len) *out_len = v->u.s.n;
    return v->u.s.p;
}

int64_t toulmin_value_as_time(const toulmin_value *v) {
    return (v && v->kind == TOULMIN_VALUE_TIME) ? v->u.i : 0;
}

size_t toulmin_value_len(const toulmin_value *v) {
    if (!v) return 0;
    switch (v->kind) {
    case TOULMIN_VALUE_LIST:   return v->u.list.n;
    case TOULMIN_VALUE_MAP:    return v->u.map.n;
    case TOULMIN_VALUE_STRING:
    case TOULMIN_VALUE_BYTES:  return v->u.s.n;
    default:                   return 0;
    }
}

toulmin_value *toulmin_value_list_at(const toulmin_value *list, size_t i) {
    if (!list || list->kind != TOULMIN_VALUE_LIST || i >= list->u.list.n) return NULL;
    return list->u.list.items[i];
}

const char *toulmin_value_map_key_at(const toulmin_value *map, size_t i) {
    if (!map || map->kind != TOULMIN_VALUE_MAP || i >= map->u.map.n) return NULL;
    return map->u.map.keys[i];
}

toulmin_value *toulmin_value_map_value_at(const toulmin_value *map, size_t i) {
    if (!map || map->kind != TOULMIN_VALUE_MAP || i >= map->u.map.n) return NULL;
    return map->u.map.vals[i];
}

bool toulmin_value_map_get(const toulmin_value *map, const char *key, toulmin_value **out) {
    if (out) *out = NULL;
    if (!map || map->kind != TOULMIN_VALUE_MAP || !key) return false;
    for (size_t i = 0; i < map->u.map.n; i++) {
        if (strcmp(map->u.map.keys[i], key) == 0) {
            if (out) *out = map->u.map.vals[i];
            return true;
        }
    }
    return false;
}

const char *const *toulmin_value_ref_path(const toulmin_value *ref, size_t *out_n) {
    if (!ref || ref->kind != TOULMIN_VALUE_REF) { if (out_n) *out_n = 0; return NULL; }
    if (out_n) *out_n = ref->u.ref.n;
    return (const char *const *)ref->u.ref.path;
}

toulmin_error *toulmin_value_as_error(const toulmin_value *v) {
    return (v && v->kind == TOULMIN_VALUE_ERROR) ? v->u.err : NULL;
}

const char *toulmin_value_ptr_type(const toulmin_value *v) {
    return (v && v->kind == TOULMIN_VALUE_PTR) ? v->u.ptr.type : NULL;
}

void *toulmin_value_ptr_data(const toulmin_value *v) {
    return (v && v->kind == TOULMIN_VALUE_PTR) ? v->u.ptr.data : NULL;
}

const char *toulmin_value_type_name(const toulmin_value *v) {
    switch (toulmin_value_kind_of(v)) {
    case TOULMIN_VALUE_NIL:    return "<nil>";
    case TOULMIN_VALUE_BOOL:   return "bool";
    case TOULMIN_VALUE_INT:    return "int64";
    case TOULMIN_VALUE_FLOAT:  return "float64";
    case TOULMIN_VALUE_STRING: return "string";
    case TOULMIN_VALUE_BYTES:  return "[]uint8";
    case TOULMIN_VALUE_TIME:   return "time.Time";
    case TOULMIN_VALUE_LIST:   return "[]interface {}";
    case TOULMIN_VALUE_MAP:    return "map[string]interface {}";
    case TOULMIN_VALUE_REF:    return "toulmin.CtxRef";
    case TOULMIN_VALUE_ERROR:
        return (v->u.err && v->u.err->type) ? v->u.err->type : "*errors.errorString";
    case TOULMIN_VALUE_PTR:    return v->u.ptr.type ? v->u.ptr.type : "unknown";
    default:                   return "any";
    }
}

/* 내부: 맵을 얕게 복사한다(자식은 retain). 실패 시 NULL. */
toulmin_value *toulmin__value_map_copy(const toulmin_value *m) {
    toulmin_value *out = toulmin_value_map();
    if (!out) return NULL;
    for (size_t i = 0; i < m->u.map.n; i++) {
        if (toulmin_value_map_set(out, m->u.map.keys[i], toulmin_value_retain(m->u.map.vals[i])) != TOULMIN_OK) {
            toulmin_value_release(out);
            return NULL;
        }
    }
    return out;
}
