#define _POSIX_C_SOURCE 200809L   /* strdup — 전 .c 공통 규약 */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

/* Go any 대응 값. 참조 계수(refs)로 수명을 관리하고 만든 뒤에는 바꾸지 않는다.
   nil 싱글턴은 refs == 0(정적)이라 retain/release가 아무것도 하지 않는다. */
struct tangine_value {
    tangine_value_kind kind;
    size_t             refs;
    union {
        bool    b;
        int64_t i;
        double  f;
        struct { char *p; size_t n; } s;        /* STRING·BYTES (NUL 종료로 보관) */
        struct { tangine_value **items; size_t n, cap; } list;
        struct { char **keys; tangine_value **vals; size_t n, cap; } map;
        struct { char **path; size_t n; } ref;
        tangine_error *err;
        struct { const char *type; void *data; void (*dtor)(void *); } ptr;
    } u;
};

static tangine_value tangine__nil_singleton = { TANGINE_VALUE_NIL, 0, { .b = false } };

static tangine_value *tangine__value_new(tangine_value_kind k) {
    tangine_value *v = calloc(1, sizeof *v);
    if (!v) return NULL;
    v->kind = k;
    v->refs = 1;
    return v;
}

tangine_value *tangine_value_nil(void) { return &tangine__nil_singleton; }

tangine_value *tangine_value_bool(bool b) {
    tangine_value *v = tangine__value_new(TANGINE_VALUE_BOOL);
    if (v) v->u.b = b;
    return v;
}

tangine_value *tangine_value_int(int64_t i) {
    tangine_value *v = tangine__value_new(TANGINE_VALUE_INT);
    if (v) v->u.i = i;
    return v;
}

tangine_value *tangine_value_float(double f) {
    tangine_value *v = tangine__value_new(TANGINE_VALUE_FLOAT);
    if (v) v->u.f = f;
    return v;
}

static tangine_value *tangine__value_buf(tangine_value_kind k, const void *p, size_t n) {
    tangine_value *v = tangine__value_new(k);
    if (!v) return NULL;
    v->u.s.p = malloc(n + 1);
    if (!v->u.s.p) { free(v); return NULL; }
    if (n) memcpy(v->u.s.p, p, n);
    v->u.s.p[n] = '\0';
    v->u.s.n = n;
    return v;
}

tangine_value *tangine_value_string(const char *s) {
    if (!s) s = "";
    return tangine__value_buf(TANGINE_VALUE_STRING, s, strlen(s));
}

tangine_value *tangine_value_string_n(const char *s, size_t n) {
    return tangine__value_buf(TANGINE_VALUE_STRING, s ? s : "", s ? n : 0);
}

tangine_value *tangine_value_bytes(const void *p, size_t n) {
    return tangine__value_buf(TANGINE_VALUE_BYTES, p, p ? n : 0);
}

tangine_value *tangine_value_time(int64_t unix_nano) {
    tangine_value *v = tangine__value_new(TANGINE_VALUE_TIME);
    if (v) v->u.i = unix_nano;
    return v;
}

tangine_value *tangine_value_list(void) { return tangine__value_new(TANGINE_VALUE_LIST); }
tangine_value *tangine_value_map(void)  { return tangine__value_new(TANGINE_VALUE_MAP); }

tangine_value *tangine_value_ref(const char *const *path, size_t n) {
    tangine_value *v = tangine__value_new(TANGINE_VALUE_REF);
    if (!v) return NULL;
    if (n) {
        v->u.ref.path = calloc(n, sizeof *v->u.ref.path);
        if (!v->u.ref.path) { free(v); return NULL; }
        for (size_t i = 0; i < n; i++) {
            v->u.ref.path[i] = strdup(path[i] ? path[i] : "");
            v->u.ref.n = i + 1;
            if (!v->u.ref.path[i]) { tangine_value_release(v); return NULL; }
        }
    }
    return v;
}

tangine_value *tangine_value_error(tangine_error *e) {
    tangine_value *v = tangine__value_new(TANGINE_VALUE_ERROR);
    if (!v) { tangine_error_free(e); return NULL; }
    v->u.err = e;
    return v;
}

tangine_value *tangine_value_ptr(const char *type, void *data, void (*dtor)(void *)) {
    tangine_value *v = tangine__value_new(TANGINE_VALUE_PTR);
    if (!v) { if (dtor) dtor(data); return NULL; }
    v->u.ptr.type = type;
    v->u.ptr.data = data;
    v->u.ptr.dtor = dtor;
    return v;
}

tangine_status tangine_value_list_append(tangine_value *list, tangine_value *item) {
    if (!list || list->kind != TANGINE_VALUE_LIST) { tangine_value_release(item); return TANGINE_ERR_INVALID_ARG; }
    if (list->u.list.n == list->u.list.cap) {
        size_t nc = list->u.list.cap ? list->u.list.cap * 2 : 4;
        tangine_value **g = realloc(list->u.list.items, nc * sizeof *g);
        if (!g) { tangine_value_release(item); return TANGINE_ERR_NOMEM; }
        list->u.list.items = g;
        list->u.list.cap = nc;
    }
    list->u.list.items[list->u.list.n++] = item;
    return TANGINE_OK;
}

tangine_status tangine_value_map_set(tangine_value *map, const char *key, tangine_value *v) {
    if (!map || map->kind != TANGINE_VALUE_MAP || !key) { tangine_value_release(v); return TANGINE_ERR_INVALID_ARG; }
    for (size_t i = 0; i < map->u.map.n; i++) {
        if (strcmp(map->u.map.keys[i], key) == 0) {
            tangine_value_release(map->u.map.vals[i]);
            map->u.map.vals[i] = v;
            return TANGINE_OK;
        }
    }
    if (map->u.map.n == map->u.map.cap) {
        size_t nc = map->u.map.cap ? map->u.map.cap * 2 : 4;
        char **gk = realloc(map->u.map.keys, nc * sizeof *gk);
        if (!gk) { tangine_value_release(v); return TANGINE_ERR_NOMEM; }
        map->u.map.keys = gk;
        tangine_value **gv = realloc(map->u.map.vals, nc * sizeof *gv);
        if (!gv) { tangine_value_release(v); return TANGINE_ERR_NOMEM; }
        map->u.map.vals = gv;
        map->u.map.cap = nc;
    }
    char *k = strdup(key);
    if (!k) { tangine_value_release(v); return TANGINE_ERR_NOMEM; }
    map->u.map.keys[map->u.map.n] = k;
    map->u.map.vals[map->u.map.n] = v;
    map->u.map.n++;
    return TANGINE_OK;
}

tangine_value *tangine_value_retain(tangine_value *v) {
    if (v && v->refs) v->refs++;
    return v;
}

void tangine_value_release(void *p) {
    tangine_value *v = p;
    if (!v || v->refs == 0) return;      /* NULL·정적 nil */
    if (--v->refs) return;
    switch (v->kind) {
    case TANGINE_VALUE_STRING:
    case TANGINE_VALUE_BYTES:
        free(v->u.s.p);
        break;
    case TANGINE_VALUE_LIST:
        for (size_t i = 0; i < v->u.list.n; i++) tangine_value_release(v->u.list.items[i]);
        free(v->u.list.items);
        break;
    case TANGINE_VALUE_MAP:
        for (size_t i = 0; i < v->u.map.n; i++) {
            free(v->u.map.keys[i]);
            tangine_value_release(v->u.map.vals[i]);
        }
        free(v->u.map.keys);
        free(v->u.map.vals);
        break;
    case TANGINE_VALUE_REF:
        for (size_t i = 0; i < v->u.ref.n; i++) free(v->u.ref.path[i]);
        free(v->u.ref.path);
        break;
    case TANGINE_VALUE_ERROR:
        tangine_error_free(v->u.err);
        break;
    case TANGINE_VALUE_PTR:
        if (v->u.ptr.dtor) v->u.ptr.dtor(v->u.ptr.data);
        break;
    default:
        break;
    }
    free(v);
}

tangine_value_kind tangine_value_kind_of(const tangine_value *v) {
    return v ? v->kind : TANGINE_VALUE_NIL;
}

bool tangine_value_is_nil(const tangine_value *v) {
    return tangine_value_kind_of(v) == TANGINE_VALUE_NIL;
}

bool tangine_value_as_bool(const tangine_value *v) {
    return v && v->kind == TANGINE_VALUE_BOOL && v->u.b;
}

int64_t tangine_value_as_int(const tangine_value *v) {
    return (v && v->kind == TANGINE_VALUE_INT) ? v->u.i : 0;
}

double tangine_value_as_float(const tangine_value *v) {
    return (v && v->kind == TANGINE_VALUE_FLOAT) ? v->u.f : 0.0;
}

const char *tangine_value_as_string(const tangine_value *v, size_t *out_len) {
    if (!v || v->kind != TANGINE_VALUE_STRING) { if (out_len) *out_len = 0; return NULL; }
    if (out_len) *out_len = v->u.s.n;
    return v->u.s.p;
}

const void *tangine_value_as_bytes(const tangine_value *v, size_t *out_len) {
    if (!v || v->kind != TANGINE_VALUE_BYTES) { if (out_len) *out_len = 0; return NULL; }
    if (out_len) *out_len = v->u.s.n;
    return v->u.s.p;
}

int64_t tangine_value_as_time(const tangine_value *v) {
    return (v && v->kind == TANGINE_VALUE_TIME) ? v->u.i : 0;
}

size_t tangine_value_len(const tangine_value *v) {
    if (!v) return 0;
    switch (v->kind) {
    case TANGINE_VALUE_LIST:   return v->u.list.n;
    case TANGINE_VALUE_MAP:    return v->u.map.n;
    case TANGINE_VALUE_STRING:
    case TANGINE_VALUE_BYTES:  return v->u.s.n;
    default:                   return 0;
    }
}

tangine_value *tangine_value_list_at(const tangine_value *list, size_t i) {
    if (!list || list->kind != TANGINE_VALUE_LIST || i >= list->u.list.n) return NULL;
    return list->u.list.items[i];
}

const char *tangine_value_map_key_at(const tangine_value *map, size_t i) {
    if (!map || map->kind != TANGINE_VALUE_MAP || i >= map->u.map.n) return NULL;
    return map->u.map.keys[i];
}

tangine_value *tangine_value_map_value_at(const tangine_value *map, size_t i) {
    if (!map || map->kind != TANGINE_VALUE_MAP || i >= map->u.map.n) return NULL;
    return map->u.map.vals[i];
}

bool tangine_value_map_get(const tangine_value *map, const char *key, tangine_value **out) {
    if (out) *out = NULL;
    if (!map || map->kind != TANGINE_VALUE_MAP || !key) return false;
    for (size_t i = 0; i < map->u.map.n; i++) {
        if (strcmp(map->u.map.keys[i], key) == 0) {
            if (out) *out = map->u.map.vals[i];
            return true;
        }
    }
    return false;
}

const char *const *tangine_value_ref_path(const tangine_value *ref, size_t *out_n) {
    if (!ref || ref->kind != TANGINE_VALUE_REF) { if (out_n) *out_n = 0; return NULL; }
    if (out_n) *out_n = ref->u.ref.n;
    return (const char *const *)ref->u.ref.path;
}

tangine_error *tangine_value_as_error(const tangine_value *v) {
    return (v && v->kind == TANGINE_VALUE_ERROR) ? v->u.err : NULL;
}

const char *tangine_value_ptr_type(const tangine_value *v) {
    return (v && v->kind == TANGINE_VALUE_PTR) ? v->u.ptr.type : NULL;
}

void *tangine_value_ptr_data(const tangine_value *v) {
    return (v && v->kind == TANGINE_VALUE_PTR) ? v->u.ptr.data : NULL;
}

const char *tangine_value_type_name(const tangine_value *v) {
    switch (tangine_value_kind_of(v)) {
    case TANGINE_VALUE_NIL:    return "<nil>";
    case TANGINE_VALUE_BOOL:   return "bool";
    case TANGINE_VALUE_INT:    return "int64";
    case TANGINE_VALUE_FLOAT:  return "float64";
    case TANGINE_VALUE_STRING: return "string";
    case TANGINE_VALUE_BYTES:  return "[]uint8";
    case TANGINE_VALUE_TIME:   return "time.Time";
    case TANGINE_VALUE_LIST:   return "[]interface {}";
    case TANGINE_VALUE_MAP:    return "map[string]interface {}";
    case TANGINE_VALUE_REF:    return "tangine.CtxRef";
    case TANGINE_VALUE_ERROR:
        return (v->u.err && v->u.err->type) ? v->u.err->type : "*errors.errorString";
    case TANGINE_VALUE_PTR:    return v->u.ptr.type ? v->u.ptr.type : "unknown";
    default:                   return "any";
    }
}

/* 내부: 맵을 얕게 복사한다(자식은 retain). 실패 시 NULL. */
tangine_value *tangine__value_map_copy(const tangine_value *m) {
    tangine_value *out = tangine_value_map();
    if (!out) return NULL;
    for (size_t i = 0; i < m->u.map.n; i++) {
        if (tangine_value_map_set(out, m->u.map.keys[i], tangine_value_retain(m->u.map.vals[i])) != TANGINE_OK) {
            tangine_value_release(out);
            return NULL;
        }
    }
    return out;
}
