#define _POSIX_C_SOURCE 200809L   /* strdup — 전 .c 공통 규약 */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

/* 풀리지 않은 CtxRef 경로("a.b") 모음. */
typedef struct toulmin__missing { char **items; size_t n, cap; bool failed; } toulmin__missing;

static char *toulmin__join(const char *const *path, size_t n, const char *sep) {
    toulmin__buf b = {0};
    toulmin__buf_puts(&b, "");
    for (size_t i = 0; i < n; i++) {
        if (i) toulmin__buf_puts(&b, sep);
        toulmin__buf_puts(&b, path[i]);
    }
    if (b.failed) { free(b.data); return NULL; }
    return b.data;
}

static void toulmin__missing_add(toulmin__missing *m, const char *const *path, size_t n) {
    char *s = toulmin__join(path, n, ".");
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

static void toulmin__missing_free(toulmin__missing *m) {
    for (size_t i = 0; i < m->n; i++) free(m->items[i]);
    free(m->items);
}

/* stepInto: 맵이면 키로 한 단계 들어간다(차용). Go는 구조체 필드도 따라가지만 C 값에는 구조체가 없다. */
static bool toulmin__step_into(const toulmin_value *cur, const char *step, toulmin_value **out) {
    *out = NULL;
    if (toulmin_value_kind_of(cur) != TOULMIN_VALUE_MAP) return false;
    return toulmin_value_map_get(cur, step, out);
}

/* readPath (1~2단계). 성공 시 *out은 차용. */
static bool toulmin__read_path(toulmin_context *ctx, const char *const *path, size_t n, toulmin_value **out) {
    *out = NULL;
    toulmin_value *v = ctx->get(ctx, path[0]);
    if (!v) return false;
    if (n == 1) { *out = v; return true; }
    return toulmin__step_into(v, path[1], out);
}

/* readRef: 모든 단계를 따라간다. 성공 시 *out은 차용. */
static bool toulmin__read_ref(toulmin_context *ctx, const char *const *path, size_t n, toulmin_value **out) {
    *out = NULL;
    if (n == 0) return false;
    toulmin_value *v = ctx->get(ctx, path[0]);
    if (!v) return false;
    for (size_t i = 1; i < n; i++) {
        toulmin_value *next;
        if (!toulmin__step_into(v, path[i], &next)) return false;
        v = next;
    }
    *out = v;
    return true;
}

/* resolveRefs: 값 안의 CtxRef를 푼 새 참조를 돌려준다(바뀐 것이 없으면 원래 값을 retain).
   풀리지 않은 참조 자리는 nil(NULL)이다. *changed는 바뀌었는지. */
static toulmin_value *toulmin__resolve_refs(toulmin_context *ctx, toulmin_value *v,
                                            toulmin__missing *miss, bool *changed) {
    *changed = false;
    switch (toulmin_value_kind_of(v)) {
    case TOULMIN_VALUE_REF: {
        size_t n;
        const char *const *p = toulmin_value_ref_path(v, &n);
        toulmin_value *r;
        *changed = true;
        if (!toulmin__read_ref(ctx, p, n, &r)) { toulmin__missing_add(miss, p, n); return NULL; }
        return toulmin_value_retain(r);
    }
    case TOULMIN_VALUE_MAP: {
        size_t len = toulmin_value_len(v);
        toulmin_value **res = len ? calloc(len, sizeof *res) : NULL;
        if (len && !res) { miss->failed = true; return toulmin_value_retain(v); }
        bool any = false;
        for (size_t i = 0; i < len; i++) {
            bool ch;
            res[i] = toulmin__resolve_refs(ctx, toulmin_value_map_value_at(v, i), miss, &ch);
            any = any || ch;
        }
        if (!any) {
            for (size_t i = 0; i < len; i++) toulmin_value_release(res[i]);
            free(res);
            return toulmin_value_retain(v);
        }
        toulmin_value *out = toulmin_value_map();
        for (size_t i = 0; i < len; i++) {
            if (!out || toulmin_value_map_set(out, toulmin_value_map_key_at(v, i), res[i]) != TOULMIN_OK) {
                miss->failed = true;
                if (!out) toulmin_value_release(res[i]);
            }
        }
        free(res);
        *changed = true;
        return out;
    }
    case TOULMIN_VALUE_LIST: {
        size_t len = toulmin_value_len(v);
        toulmin_value **res = len ? calloc(len, sizeof *res) : NULL;
        if (len && !res) { miss->failed = true; return toulmin_value_retain(v); }
        bool any = false;
        for (size_t i = 0; i < len; i++) {
            bool ch;
            res[i] = toulmin__resolve_refs(ctx, toulmin_value_list_at(v, i), miss, &ch);
            any = any || ch;
        }
        if (!any) {
            for (size_t i = 0; i < len; i++) toulmin_value_release(res[i]);
            free(res);
            return toulmin_value_retain(v);
        }
        toulmin_value *out = toulmin_value_list();
        for (size_t i = 0; i < len; i++) {
            if (!out || toulmin_value_list_append(out, res[i]) != TOULMIN_OK) {
                miss->failed = true;
                if (!out) toulmin_value_release(res[i]);
            }
        }
        free(res);
        *changed = true;
        return out;
    }
    default:
        return toulmin_value_retain(v);
    }
}

/* specs.input(name): 이름이 같은 첫 InSpec. */
static bool toulmin__input(toulmin_spec *const *specs, size_t n, const char *name, toulmin__io_view *view) {
    for (size_t i = 0; i < n; i++)
        if (toulmin__in_view(specs[i], view) && strcmp(view->name, name) == 0) return true;
    return false;
}

/* InSpec.resolve. *out은 참조 하나(NULL = nil). ok는 값이 있는지. */
static bool toulmin__in_resolve(toulmin_context *ctx, const toulmin__io_view *in,
                                toulmin_value **out, toulmin__missing *miss) {
    *out = NULL;
    if (in->n_path > 0) {
        toulmin_value *v;
        bool ok = toulmin__read_path(ctx, in->path, in->n_path, &v);
        *out = toulmin_value_retain(v);
        return ok;
    }
    bool ch;
    *out = toulmin__resolve_refs(ctx, in->value, miss, &ch);
    bool is_ref = toulmin_value_kind_of(in->value) == TOULMIN_VALUE_REF;
    return !is_ref || miss->n == 0;
}

static int toulmin__cmp_str(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* Go %T의 영값 이름(want). */
static const char *toulmin__kind_name(toulmin_value_kind k) {
    switch (k) {
    case TOULMIN_VALUE_BOOL:   return "bool";
    case TOULMIN_VALUE_INT:    return "int64";
    case TOULMIN_VALUE_FLOAT:  return "float64";
    case TOULMIN_VALUE_STRING: return "string";
    case TOULMIN_VALUE_BYTES:  return "[]uint8";
    case TOULMIN_VALUE_TIME:   return "time.Time";
    case TOULMIN_VALUE_LIST:   return "[]interface {}";
    case TOULMIN_VALUE_MAP:    return "map[string]interface {}";
    case TOULMIN_VALUE_REF:    return "toulmin.CtxRef";
    case TOULMIN_VALUE_ERROR:  return "error";
    case TOULMIN_VALUE_PTR:    return "pointer";
    default:                   return "<nil>";
    }
}

/* castArg: nil은 영값(NULL)·오류 없음. 형이 다르면 오류. v는 가져간다. */
static toulmin_error *toulmin__cast(const char *name, toulmin_value *v, toulmin_value_kind want,
                                    toulmin_value **out) {
    *out = NULL;
    if (toulmin_value_is_nil(v)) { toulmin_value_release(v); return NULL; }
    if (want != TOULMIN_VALUE_ANY && toulmin_value_kind_of(v) != want) {
        toulmin_error *e = toulmin_errorf("toulmin: input \"%s\": want %s, got %s", name,
                                          toulmin__kind_name(want), toulmin_value_type_name(v));
        toulmin_value_release(v);
        return e;
    }
    *out = v;
    return NULL;
}

toulmin_error *toulmin_arg(toulmin_context *ctx, toulmin_spec *const *specs, size_t n_specs,
                           const char *name, toulmin_value_kind want, toulmin_value **out) {
    *out = NULL;
    toulmin__io_view in;
    if (!toulmin__input(specs, n_specs, name, &in))
        return toulmin_errorf("toulmin: missing input \"%s\"", name);
    toulmin__missing miss = {0};
    toulmin_value *v;
    bool ok = toulmin__in_resolve(ctx, &in, &v, &miss);
    if (miss.n > 0) {
        qsort(miss.items, miss.n, sizeof *miss.items, toulmin__cmp_str);
        char *joined = toulmin__join((const char *const *)miss.items, miss.n, ", ");
        toulmin_error *e = toulmin_errorf("toulmin: input \"%s\": unresolved ref %s", name, joined ? joined : "");
        free(joined);
        toulmin__missing_free(&miss);
        toulmin_value_release(v);
        return e;
    }
    toulmin__missing_free(&miss);
    if (!ok) {
        char *joined = toulmin__join(in.path, in.n_path, ".");
        toulmin_error *e = toulmin_errorf("toulmin: missing input \"%s\": path %s absent", name, joined ? joined : "");
        free(joined);
        toulmin_value_release(v);
        return e;
    }
    if (toulmin_value_is_nil(v)) {
        toulmin_value_release(v);
        return toulmin_errorf("toulmin: input \"%s\": nil value", name);
    }
    return toulmin__cast(name, v, want, out);
}

bool toulmin_specs_get(toulmin_context *ctx, toulmin_spec *const *specs, size_t n_specs,
                       const char *name, toulmin_value **out) {
    *out = NULL;
    toulmin__io_view in;
    if (!toulmin__input(specs, n_specs, name, &in)) return false;
    toulmin__missing miss = {0};
    toulmin_value *v;
    bool ok = toulmin__in_resolve(ctx, &in, &v, &miss);
    toulmin__missing_free(&miss);
    if (!ok) { toulmin_value_release(v); return false; }
    *out = v;
    return true;
}

toulmin_error *toulmin_opt_arg(toulmin_context *ctx, toulmin_spec *const *specs, size_t n_specs,
                               const char *name, toulmin_value_kind want, toulmin_value **out) {
    *out = NULL;
    toulmin_value *v;
    if (!toulmin_specs_get(ctx, specs, n_specs, name, &v)) return NULL;
    return toulmin__cast(name, v, want, out);
}

/* writePath: 1단계면 그대로, 2단계면 ctx[path0]의 맵을 복사해 키를 더한다(copy-on-write). v는 가져간다. */
static toulmin_error *toulmin__write_path(toulmin_context *ctx, const char *const *path, size_t n,
                                          toulmin_value *v) {
    if (n == 1) { ctx->set(ctx, path[0], v); return NULL; }
    toulmin_value *cur = ctx->get(ctx, path[0]);
    toulmin_value *next = NULL;
    if (toulmin_value_is_nil(cur)) {
        next = toulmin_value_map();
    } else if (toulmin_value_kind_of(cur) == TOULMIN_VALUE_MAP) {
        next = toulmin__value_map_copy(cur);
    } else {
        toulmin_value_release(v);
        return toulmin_errorf("toulmin: cannot write %s[\"%s\"]: ctx[\"%s\"] is %s, not map[string]any",
                              path[0], path[1], path[0], toulmin_value_type_name(cur));
    }
    if (!next || toulmin_value_map_set(next, path[1], v) != TOULMIN_OK) {
        if (!next) toulmin_value_release(v);
        toulmin_value_release(next);
        return toulmin_errorf("toulmin: out of memory");
    }
    ctx->set(ctx, path[0], next);
    return NULL;
}

toulmin_error *toulmin_specs_set(toulmin_context *ctx, toulmin_spec *const *specs, size_t n_specs,
                                 const char *name, toulmin_value *v) {
    for (size_t i = 0; i < n_specs; i++) {
        toulmin__io_view out;
        if (!toulmin__out_view(specs[i], &out) || strcmp(out.name, name) != 0) continue;
        toulmin_error *e = toulmin_spec_validate_error(specs[i]);
        if (e) { toulmin_value_release(v); return e; }
        return toulmin__write_path(ctx, out.path, out.n_path, v);
    }
    toulmin_value_release(v);
    return NULL;
}

toulmin_value *toulmin_fact(toulmin_value *where, toulmin_value *expected, toulmin_value *actual) {
    toulmin_value *m = toulmin_value_map();
    if (!m) {
        toulmin_value_release(where);
        toulmin_value_release(expected);
        toulmin_value_release(actual);
        return NULL;
    }
    toulmin_value_map_set(m, "Where", where);
    toulmin_value_map_set(m, "Expected", expected);
    toulmin_value_map_set(m, "Actual", actual);
    return m;
}
