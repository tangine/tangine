#define _POSIX_C_SOURCE 200809L   /* strdup — 전 .c 공통 규약 */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

/* 풀리지 않은 CtxRef 경로("a.b") 모음. */
typedef struct tangine__missing { char **items; size_t n, cap; bool failed; } tangine__missing;

static char *tangine__join(const char *const *path, size_t n, const char *sep) {
    tangine__buf b = {0};
    tangine__buf_puts(&b, "");
    for (size_t i = 0; i < n; i++) {
        if (i) tangine__buf_puts(&b, sep);
        tangine__buf_puts(&b, path[i]);
    }
    if (b.failed) { free(b.data); return NULL; }
    return b.data;
}

static void tangine__missing_add(tangine__missing *m, const char *const *path, size_t n) {
    char *s = tangine__join(path, n, ".");
    if (!s) { m->failed = true; return; }
    if (m->n == m->cap) {
        size_t nc = m->cap ? m->cap * 2 : 4;
        char **g = realloc(m->items, nc * sizeof *g);
        if (!g) { free(s); m->failed = true; return; }
        m->items = g;
        m->cap = nc;
    }
    m->items[m->n++] = s;
}

static void tangine__missing_free(tangine__missing *m) {
    for (size_t i = 0; i < m->n; i++) free(m->items[i]);
    free(m->items);
}

/* stepInto: 맵이면 키로 한 단계 들어간다(차용). Go는 구조체 필드도 따라가지만 C 값에는 구조체가 없다. */
static bool tangine__step_into(const tangine_value *cur, const char *step, tangine_value **out) {
    *out = NULL;
    if (tangine_value_kind_of(cur) != TANGINE_VALUE_MAP) return false;
    return tangine_value_map_get(cur, step, out);
}

/* readPath (1~2단계). 성공 시 *out은 차용. */
static bool tangine__read_path(tangine_context *ctx, const char *const *path, size_t n, tangine_value **out) {
    *out = NULL;
    tangine_value *v = ctx->get(ctx, path[0]);
    if (!v) return false;
    if (n == 1) { *out = v; return true; }
    return tangine__step_into(v, path[1], out);
}

/* readRef: 모든 단계를 따라간다. 성공 시 *out은 차용. */
static bool tangine__read_ref(tangine_context *ctx, const char *const *path, size_t n, tangine_value **out) {
    *out = NULL;
    if (n == 0) return false;
    tangine_value *v = ctx->get(ctx, path[0]);
    if (!v) return false;
    for (size_t i = 1; i < n; i++) {
        tangine_value *next;
        if (!tangine__step_into(v, path[i], &next)) return false;
        v = next;
    }
    *out = v;
    return true;
}

/* resolveRefs: 값 안의 CtxRef를 푼 새 참조를 돌려준다(바뀐 것이 없으면 원래 값을 retain).
   풀리지 않은 참조 자리는 nil(NULL)이다. *changed는 바뀌었는지. */
static tangine_value *tangine__resolve_refs(tangine_context *ctx, tangine_value *v,
                                            tangine__missing *miss, bool *changed) {
    *changed = false;
    switch (tangine_value_kind_of(v)) {
    case TANGINE_VALUE_REF: {
        size_t n;
        const char *const *p = tangine_value_ref_path(v, &n);
        tangine_value *r;
        *changed = true;
        if (!tangine__read_ref(ctx, p, n, &r)) { tangine__missing_add(miss, p, n); return NULL; }
        return tangine_value_retain(r);
    }
    case TANGINE_VALUE_MAP: {
        size_t len = tangine_value_len(v);
        tangine_value **res = len ? calloc(len, sizeof *res) : NULL;
        if (len && !res) { miss->failed = true; return tangine_value_retain(v); }
        bool any = false;
        for (size_t i = 0; i < len; i++) {
            bool ch;
            res[i] = tangine__resolve_refs(ctx, tangine_value_map_value_at(v, i), miss, &ch);
            any = any || ch;
        }
        if (!any) {
            for (size_t i = 0; i < len; i++) tangine_value_release(res[i]);
            free(res);
            return tangine_value_retain(v);
        }
        tangine_value *out = tangine_value_map();
        for (size_t i = 0; i < len; i++) {
            if (!out || tangine_value_map_set(out, tangine_value_map_key_at(v, i), res[i]) != TANGINE_OK) {
                miss->failed = true;
                if (!out) tangine_value_release(res[i]);
            }
        }
        free(res);
        *changed = true;
        return out;
    }
    case TANGINE_VALUE_LIST: {
        size_t len = tangine_value_len(v);
        tangine_value **res = len ? calloc(len, sizeof *res) : NULL;
        if (len && !res) { miss->failed = true; return tangine_value_retain(v); }
        bool any = false;
        for (size_t i = 0; i < len; i++) {
            bool ch;
            res[i] = tangine__resolve_refs(ctx, tangine_value_list_at(v, i), miss, &ch);
            any = any || ch;
        }
        if (!any) {
            for (size_t i = 0; i < len; i++) tangine_value_release(res[i]);
            free(res);
            return tangine_value_retain(v);
        }
        tangine_value *out = tangine_value_list();
        for (size_t i = 0; i < len; i++) {
            if (!out || tangine_value_list_append(out, res[i]) != TANGINE_OK) {
                miss->failed = true;
                if (!out) tangine_value_release(res[i]);
            }
        }
        free(res);
        *changed = true;
        return out;
    }
    default:
        return tangine_value_retain(v);
    }
}

/* specs.input(name): 이름이 같은 첫 InSpec. */
static bool tangine__input(tangine_spec *const *specs, size_t n, const char *name, tangine__io_view *view) {
    for (size_t i = 0; i < n; i++)
        if (tangine__in_view(specs[i], view) && strcmp(view->name, name) == 0) return true;
    return false;
}

/* InSpec.resolve. *out은 참조 하나(NULL = nil). ok는 값이 있는지. */
static bool tangine__in_resolve(tangine_context *ctx, const tangine__io_view *in,
                                tangine_value **out, tangine__missing *miss) {
    *out = NULL;
    if (in->n_path > 0) {
        tangine_value *v;
        bool ok = tangine__read_path(ctx, in->path, in->n_path, &v);
        *out = tangine_value_retain(v);
        return ok;
    }
    bool ch;
    *out = tangine__resolve_refs(ctx, in->value, miss, &ch);
    bool is_ref = tangine_value_kind_of(in->value) == TANGINE_VALUE_REF;
    return !is_ref || miss->n == 0;
}

static int tangine__cmp_str(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* Go %T의 영값 이름(want). */
static const char *tangine__kind_name(tangine_value_kind k) {
    switch (k) {
    case TANGINE_VALUE_BOOL:   return "bool";
    case TANGINE_VALUE_INT:    return "int64";
    case TANGINE_VALUE_FLOAT:  return "float64";
    case TANGINE_VALUE_STRING: return "string";
    case TANGINE_VALUE_BYTES:  return "[]uint8";
    case TANGINE_VALUE_TIME:   return "time.Time";
    case TANGINE_VALUE_LIST:   return "[]interface {}";
    case TANGINE_VALUE_MAP:    return "map[string]interface {}";
    case TANGINE_VALUE_REF:    return "tangine.CtxRef";
    case TANGINE_VALUE_ERROR:  return "error";
    case TANGINE_VALUE_PTR:    return "pointer";
    default:                   return "<nil>";
    }
}

/* castArg: nil은 영값(NULL)·오류 없음. 형이 다르면 오류. v는 가져간다. */
static tangine_error *tangine__cast(const char *name, tangine_value *v, tangine_value_kind want,
                                    tangine_value **out) {
    *out = NULL;
    if (tangine_value_is_nil(v)) { tangine_value_release(v); return NULL; }
    if (want != TANGINE_VALUE_ANY && tangine_value_kind_of(v) != want) {
        tangine_error *e = tangine_errorf("tangine: input \"%s\": want %s, got %s", name,
                                          tangine__kind_name(want), tangine_value_type_name(v));
        tangine_value_release(v);
        return e;
    }
    *out = v;
    return NULL;
}

tangine_error *tangine_arg(tangine_context *ctx, tangine_spec *const *specs, size_t n_specs,
                           const char *name, tangine_value_kind want, tangine_value **out) {
    *out = NULL;
    tangine__io_view in;
    if (!tangine__input(specs, n_specs, name, &in))
        return tangine_errorf("tangine: missing input \"%s\"", name);
    tangine__missing miss = {0};
    tangine_value *v;
    bool ok = tangine__in_resolve(ctx, &in, &v, &miss);
    if (miss.n > 0) {
        qsort(miss.items, miss.n, sizeof *miss.items, tangine__cmp_str);
        char *joined = tangine__join((const char *const *)miss.items, miss.n, ", ");
        tangine_error *e = tangine_errorf("tangine: input \"%s\": unresolved ref %s", name, joined ? joined : "");
        free(joined);
        tangine__missing_free(&miss);
        tangine_value_release(v);
        return e;
    }
    tangine__missing_free(&miss);
    if (!ok) {
        char *joined = tangine__join(in.path, in.n_path, ".");
        tangine_error *e = tangine_errorf("tangine: missing input \"%s\": path %s absent", name, joined ? joined : "");
        free(joined);
        tangine_value_release(v);
        return e;
    }
    if (tangine_value_is_nil(v)) {
        tangine_value_release(v);
        return tangine_errorf("tangine: input \"%s\": nil value", name);
    }
    return tangine__cast(name, v, want, out);
}

bool tangine_specs_get(tangine_context *ctx, tangine_spec *const *specs, size_t n_specs,
                       const char *name, tangine_value **out) {
    *out = NULL;
    tangine__io_view in;
    if (!tangine__input(specs, n_specs, name, &in)) return false;
    tangine__missing miss = {0};
    tangine_value *v;
    bool ok = tangine__in_resolve(ctx, &in, &v, &miss);
    tangine__missing_free(&miss);
    if (!ok) { tangine_value_release(v); return false; }
    *out = v;
    return true;
}

tangine_error *tangine_opt_arg(tangine_context *ctx, tangine_spec *const *specs, size_t n_specs,
                               const char *name, tangine_value_kind want, tangine_value **out) {
    *out = NULL;
    tangine_value *v;
    if (!tangine_specs_get(ctx, specs, n_specs, name, &v)) return NULL;
    return tangine__cast(name, v, want, out);
}

/* writePath: 1단계면 그대로, 2단계면 ctx[path0]의 맵을 복사해 키를 더한다(copy-on-write). v는 가져간다. */
static tangine_error *tangine__write_path(tangine_context *ctx, const char *const *path, size_t n,
                                          tangine_value *v) {
    if (n == 1) { ctx->set(ctx, path[0], v); return NULL; }
    tangine_value *cur = ctx->get(ctx, path[0]);
    tangine_value *next = NULL;
    if (tangine_value_is_nil(cur)) {
        next = tangine_value_map();
    } else if (tangine_value_kind_of(cur) == TANGINE_VALUE_MAP) {
        next = tangine__value_map_copy(cur);
    } else {
        tangine_value_release(v);
        return tangine_errorf("tangine: cannot write %s[\"%s\"]: ctx[\"%s\"] is %s, not map[string]any",
                              path[0], path[1], path[0], tangine_value_type_name(cur));
    }
    if (!next || tangine_value_map_set(next, path[1], v) != TANGINE_OK) {
        if (!next) tangine_value_release(v);
        tangine_value_release(next);
        return tangine_errorf("tangine: out of memory");
    }
    ctx->set(ctx, path[0], next);
    return NULL;
}

tangine_error *tangine_specs_set(tangine_context *ctx, tangine_spec *const *specs, size_t n_specs,
                                 const char *name, tangine_value *v) {
    for (size_t i = 0; i < n_specs; i++) {
        tangine__io_view out;
        if (!tangine__out_view(specs[i], &out) || strcmp(out.name, name) != 0) continue;
        tangine_error *e = tangine_spec_validate_error(specs[i]);
        if (e) { tangine_value_release(v); return e; }
        return tangine__write_path(ctx, out.path, out.n_path, v);
    }
    tangine_value_release(v);
    return NULL;
}

tangine_value *tangine_fact(tangine_value *where, tangine_value *expected, tangine_value *actual) {
    tangine_value *m = tangine_value_map();
    if (!m) {
        tangine_value_release(where);
        tangine_value_release(expected);
        tangine_value_release(actual);
        return NULL;
    }
    tangine_value_map_set(m, "Where", where);
    tangine_value_map_set(m, "Expected", expected);
    tangine_value_map_set(m, "Actual", actual);
    return m;
}
