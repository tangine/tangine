#define _POSIX_C_SOURCE 200809L   /* strdup — 전 .c 공통 규약 */

#include "internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* InSpec / OutSpec / StringListSpec 실체. tangine_spec을 첫 멤버로 두어 data가 자기 자신을 가리킨다. */
typedef struct tangine__io_spec {
    tangine_spec   base;
    char          *name;       /* Name */
    char          *spec_name;  /* "in:"+Name / "out:"+Name / StringListSpec 이름 */
    char         **path;       /* Path (복사본) */
    size_t         n_path;
    tangine_value *value;      /* InSpec Value (NULL = nil) */
    char         **items;      /* StringListSpec items */
    size_t         n_items;
    char          *id;         /* 규칙 ID 조합용 정체성 문자열 */
} tangine__io_spec;

static const char *tangine__io_name(const tangine_spec *s) {
    return ((const tangine__io_spec *)s->data)->spec_name;
}
static const char *tangine__io_id(const tangine_spec *s) {
    return ((const tangine__io_spec *)s->data)->id;
}

/* 이름 함수 포인터로 종류를 가린다(같은 구현을 쓰지 않도록 종류마다 따로 둔다). */
static tangine_status tangine__in_validate(const tangine_spec *s);
static tangine_status tangine__out_validate(const tangine_spec *s);
static tangine_status tangine__list_validate(const tangine_spec *s);

static bool tangine__is_in(const tangine_spec *s)   { return s && s->validate == tangine__in_validate; }
static bool tangine__is_out(const tangine_spec *s)  { return s && s->validate == tangine__out_validate; }
static bool tangine__is_list(const tangine_spec *s) { return s && s->validate == tangine__list_validate; }

const tangine__io_view *tangine__in_view(const tangine_spec *s, tangine__io_view *view) {
    if (!tangine__is_in(s)) return NULL;
    const tangine__io_spec *x = s->data;
    view->name = x->name;
    view->path = (const char *const *)x->path;
    view->n_path = x->n_path;
    view->value = x->value;
    return view;
}

const tangine__io_view *tangine__out_view(const tangine_spec *s, tangine__io_view *view) {
    if (!tangine__is_out(s)) return NULL;
    const tangine__io_spec *x = s->data;
    view->name = x->name;
    view->path = (const char *const *)x->path;
    view->n_path = x->n_path;
    view->value = NULL;
    return view;
}

/* validatePath: 경로는 1~2단계, 빈 단계 없음. */
static tangine_error *tangine__validate_path(const char *kind, const char *name,
                                             char *const *path, size_t n) {
    if (n < 1 || n > 2)
        return tangine_errorf("%s spec \"%s\": path must have 1 or 2 steps, got %zu", kind, name, n);
    for (size_t i = 0; i < n; i++)
        if (!path[i] || path[i][0] == '\0')
            return tangine_errorf("%s spec \"%s\": empty path step", kind, name);
    return NULL;
}

tangine_error *tangine_spec_validate_error(const tangine_spec *s) {
    if (!s) return tangine_errorf("spec is nil");
    const tangine__io_spec *x = s->data;
    if (tangine__is_in(s)) {
        if (x->name[0] == '\0') return tangine_errorf("in spec: name is empty");
        if (x->n_path == 0) return NULL;
        return tangine__validate_path("in", x->name, x->path, x->n_path);
    }
    if (tangine__is_out(s)) {
        if (x->name[0] == '\0') return tangine_errorf("out spec: name is empty");
        if (x->n_path && !strcmp(x->path[0], "judgments"))
            return tangine_errorf("out spec: judgments is read-only");
        return tangine__validate_path("out", x->name, x->path, x->n_path);
    }
    if (tangine__is_list(s)) {
        if (x->spec_name[0] == '\0') return tangine_errorf("string list Spec name is empty");
        return NULL;
    }
    if (s->validate && s->validate(s) != TANGINE_OK)
        return tangine_errorf("spec %s: invalid", s->name ? s->name(s) : "");
    return NULL;
}

static tangine_status tangine__status_of(const tangine_spec *s) {
    tangine_error *e = tangine_spec_validate_error(s);
    if (!e) return TANGINE_OK;
    tangine_error_free(e);
    return TANGINE_ERR_INVALID_ARG;
}
static tangine_status tangine__in_validate(const tangine_spec *s)   { return tangine__status_of(s); }
static tangine_status tangine__out_validate(const tangine_spec *s)  { return tangine__status_of(s); }
static tangine_status tangine__list_validate(const tangine_spec *s) { return tangine__status_of(s); }

static char **tangine__copy_strs(const char *const *src, size_t n) {
    if (n == 0) return NULL;
    char **out = calloc(n, sizeof *out);
    if (!out) return NULL;
    for (size_t i = 0; i < n; i++) {
        out[i] = strdup(src[i] ? src[i] : "");
        if (!out[i]) {
            for (size_t j = 0; j < i; j++) free(out[j]);
            free(out);
            return NULL;
        }
    }
    return out;
}

static char *tangine__concat(const char *a, const char *b) {
    size_t n = strlen(a) + strlen(b) + 1;
    char *s = malloc(n);
    if (s) snprintf(s, n, "%s%s", a, b);
    return s;
}

/* 정체성 문자열: spec 이름 + {path, value} 직렬화(Go ruleID의 SpecName()+json.Marshal 대응). */
static char *tangine__make_id(const tangine__io_spec *x) {
    tangine__buf b = {0};
    tangine__buf_puts(&b, x->spec_name);
    tangine__buf_puts(&b, "{\"Path\":[");
    for (size_t i = 0; i < x->n_path; i++) {
        if (i) tangine__buf_puts(&b, ",");
        tangine__buf_json_string(&b, x->path[i], strlen(x->path[i]));
    }
    tangine__buf_puts(&b, "],\"Value\":");
    tangine__value_encode(&b, x->value);
    if (x->n_items) {
        tangine__buf_puts(&b, ",\"Items\":[");
        for (size_t i = 0; i < x->n_items; i++) {
            if (i) tangine__buf_puts(&b, ",");
            tangine__buf_json_string(&b, x->items[i], strlen(x->items[i]));
        }
        tangine__buf_puts(&b, "]");
    }
    tangine__buf_puts(&b, "}");
    if (b.failed) { free(b.data); return NULL; }
    return b.data;
}

static tangine__io_spec *tangine__io_new(const char *name, const char *prefix,
                                         tangine_status (*validate)(const tangine_spec *)) {
    tangine__io_spec *x = calloc(1, sizeof *x);
    if (!x) return NULL;
    x->name = strdup(name ? name : "");
    x->spec_name = x->name ? tangine__concat(prefix, x->name) : NULL;
    x->base.name = tangine__io_name;
    x->base.validate = validate;
    x->base.id = tangine__io_id;
    x->base.data = x;
    return x;
}

static tangine_spec *tangine__io_finish(tangine__io_spec *x) {
    if (x->spec_name) x->id = tangine__make_id(x);
    if (!x->name || !x->spec_name || !x->id) { tangine_spec_free(&x->base); return NULL; }
    return &x->base;
}

tangine_spec *tangine_in_spec_value(const char *name, tangine_value *value) {
    tangine__io_spec *x = tangine__io_new(name, "in:", tangine__in_validate);
    if (!x) { tangine_value_release(value); return NULL; }
    x->value = value;
    return tangine__io_finish(x);
}

tangine_spec *tangine_in_spec_path(const char *name, const char *const *path, size_t n_path) {
    tangine__io_spec *x = tangine__io_new(name, "in:", tangine__in_validate);
    if (!x) return NULL;
    x->path = tangine__copy_strs(path, n_path);
    x->n_path = x->path ? n_path : 0;
    if (n_path && !x->path) { tangine_spec_free(&x->base); return NULL; }
    return tangine__io_finish(x);
}

tangine_spec *tangine_out_spec(const char *name, const char *const *path, size_t n_path) {
    tangine__io_spec *x = tangine__io_new(name, "out:", tangine__out_validate);
    if (!x) return NULL;
    x->path = tangine__copy_strs(path, n_path);
    x->n_path = x->path ? n_path : 0;
    if (n_path && !x->path) { tangine_spec_free(&x->base); return NULL; }
    return tangine__io_finish(x);
}

tangine_spec *tangine_new_string_list_spec(const char *name, const char *const *items, size_t n) {
    tangine__io_spec *x = tangine__io_new(name, "", tangine__list_validate);
    if (!x) return NULL;
    x->items = tangine__copy_strs(items, n);
    x->n_items = x->items ? n : 0;
    if (n && !x->items) { tangine_spec_free(&x->base); return NULL; }
    return tangine__io_finish(x);
}

const char *const *tangine_string_list_spec_items(const tangine_spec *s, size_t *out_n) {
    if (!tangine__is_list(s)) { if (out_n) *out_n = 0; return NULL; }
    const tangine__io_spec *x = s->data;
    if (out_n) *out_n = x->n_items;
    static const char *const empty[1] = { NULL };
    return x->items ? (const char *const *)x->items : empty;
}

const char *tangine_in_spec_name(const tangine_spec *s) {
    return tangine__is_in(s) ? ((const tangine__io_spec *)s->data)->name : NULL;
}

const char *tangine_out_spec_name(const tangine_spec *s) {
    return tangine__is_out(s) ? ((const tangine__io_spec *)s->data)->name : NULL;
}

void tangine_spec_free(tangine_spec *s) {
    if (!s || !(tangine__is_in(s) || tangine__is_out(s) || tangine__is_list(s))) return;
    tangine__io_spec *x = s->data;
    for (size_t i = 0; i < x->n_path; i++) free(x->path[i]);
    free(x->path);
    for (size_t i = 0; i < x->n_items; i++) free(x->items[i]);
    free(x->items);
    tangine_value_release(x->value);
    free(x->name);
    free(x->spec_name);
    free(x->id);
    free(x);
}
