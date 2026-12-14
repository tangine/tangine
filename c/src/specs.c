#define _POSIX_C_SOURCE 200809L   /* strdup — 전 .c 공통 규약 */

#include "internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* InSpec / OutSpec / StringListSpec 실체. toulmin_spec을 첫 멤버로 두어 data가 자기 자신을 가리킨다. */
typedef struct toulmin__io_spec {
    toulmin_spec   base;
    char          *name;       /* Name */
    char          *spec_name;  /* "in:"+Name / "out:"+Name / StringListSpec 이름 */
    char         **path;       /* Path (복사본) */
    size_t         n_path;
    toulmin_value *value;      /* InSpec Value (NULL = nil) */
    char         **items;      /* StringListSpec items */
    size_t         n_items;
    char          *id;         /* 규칙 ID 조합용 정체성 문자열 */
} toulmin__io_spec;

static const char *toulmin__io_name(const toulmin_spec *s) {
    return ((const toulmin__io_spec *)s->data)->spec_name;
}
static const char *toulmin__io_id(const toulmin_spec *s) {
    return ((const toulmin__io_spec *)s->data)->id;
}

/* 이름 함수 포인터로 종류를 가린다(같은 구현을 쓰지 않도록 종류마다 따로 둔다). */
static toulmin_status toulmin__in_validate(const toulmin_spec *s);
static toulmin_status toulmin__out_validate(const toulmin_spec *s);
static toulmin_status toulmin__list_validate(const toulmin_spec *s);

static bool toulmin__is_in(const toulmin_spec *s)   { return s && s->validate == toulmin__in_validate; }
static bool toulmin__is_out(const toulmin_spec *s)  { return s && s->validate == toulmin__out_validate; }
static bool toulmin__is_list(const toulmin_spec *s) { return s && s->validate == toulmin__list_validate; }

const toulmin__io_view *toulmin__in_view(const toulmin_spec *s, toulmin__io_view *view) {
    if (!toulmin__is_in(s)) return NULL;
    const toulmin__io_spec *x = s->data;
    view->name = x->name;
    view->path = (const char *const *)x->path;
    view->n_path = x->n_path;
    view->value = x->value;
    return view;
}

const toulmin__io_view *toulmin__out_view(const toulmin_spec *s, toulmin__io_view *view) {
    if (!toulmin__is_out(s)) return NULL;
    const toulmin__io_spec *x = s->data;
    view->name = x->name;
    view->path = (const char *const *)x->path;
    view->n_path = x->n_path;
    view->value = NULL;
    return view;
}

/* validatePath: 경로는 1~2단계, 빈 단계 없음. */
static toulmin_error *toulmin__validate_path(const char *kind, const char *name,
                                             char *const *path, size_t n) {
    if (n < 1 || n > 2)
        return toulmin_errorf("%s spec \"%s\": path must have 1 or 2 steps, got %zu", kind, name, n);
    for (size_t i = 0; i < n; i++)
        if (!path[i] || path[i][0] == '\0')
            return toulmin_errorf("%s spec \"%s\": empty path step", kind, name);
    return NULL;
}

toulmin_error *toulmin_spec_validate_error(const toulmin_spec *s) {
    if (!s) return toulmin_errorf("spec is nil");
    const toulmin__io_spec *x = s->data;
    if (toulmin__is_in(s)) {
        if (x->name[0] == '\0') return toulmin_errorf("in spec: name is empty");
        if (x->n_path == 0) return NULL;
        return toulmin__validate_path("in", x->name, x->path, x->n_path);
    }
    if (toulmin__is_out(s)) {
        if (x->name[0] == '\0') return toulmin_errorf("out spec: name is empty");
        if (x->n_path && !strcmp(x->path[0], "judgments"))
            return toulmin_errorf("out spec: judgments is read-only");
        return toulmin__validate_path("out", x->name, x->path, x->n_path);
    }
    if (toulmin__is_list(s)) {
        if (x->spec_name[0] == '\0') return toulmin_errorf("string list Spec name is empty");
        return NULL;
    }
    if (s->validate && s->validate(s) != TOULMIN_OK)
        return toulmin_errorf("spec %s: invalid", s->name ? s->name(s) : "");
    return NULL;
}

static toulmin_status toulmin__status_of(const toulmin_spec *s) {
    toulmin_error *e = toulmin_spec_validate_error(s);
    if (!e) return TOULMIN_OK;
    toulmin_error_free(e);
    return TOULMIN_ERR_INVALID_ARG;
}
static toulmin_status toulmin__in_validate(const toulmin_spec *s)   { return toulmin__status_of(s); }
static toulmin_status toulmin__out_validate(const toulmin_spec *s)  { return toulmin__status_of(s); }
static toulmin_status toulmin__list_validate(const toulmin_spec *s) { return toulmin__status_of(s); }

static char **toulmin__copy_strs(const char *const *src, size_t n) {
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

static char *toulmin__concat(const char *a, const char *b) {
    size_t n = strlen(a) + strlen(b) + 1;
    char *s = malloc(n);
    if (s) snprintf(s, n, "%s%s", a, b);
    return s;
}

/* 정체성 문자열: spec 이름 + {path, value} 직렬화(Go ruleID의 SpecName()+json.Marshal 대응). */
static char *toulmin__make_id(const toulmin__io_spec *x) {
    toulmin__buf b = {0};
    toulmin__buf_puts(&b, x->spec_name);
    toulmin__buf_puts(&b, "{\"Path\":[");
    for (size_t i = 0; i < x->n_path; i++) {
        if (i) toulmin__buf_puts(&b, ",");
        toulmin__buf_json_string(&b, x->path[i], strlen(x->path[i]));
    }
    toulmin__buf_puts(&b, "],\"Value\":");
    toulmin__value_encode(&b, x->value);
    if (x->n_items) {
        toulmin__buf_puts(&b, ",\"Items\":[");
        for (size_t i = 0; i < x->n_items; i++) {
            if (i) toulmin__buf_puts(&b, ",");
            toulmin__buf_json_string(&b, x->items[i], strlen(x->items[i]));
        }
        toulmin__buf_puts(&b, "]");
    }
    toulmin__buf_puts(&b, "}");
    if (b.failed) { free(b.data); return NULL; }
    return b.data;
}

static toulmin__io_spec *toulmin__io_new(const char *name, const char *prefix,
                                         toulmin_status (*validate)(const toulmin_spec *)) {
    toulmin__io_spec *x = calloc(1, sizeof *x);
    if (!x) return NULL;
    x->name = strdup(name ? name : "");
    x->spec_name = x->name ? toulmin__concat(prefix, x->name) : NULL;
    x->base.name = toulmin__io_name;
    x->base.validate = validate;
    x->base.id = toulmin__io_id;
    x->base.data = x;
    return x;
}

static toulmin_spec *toulmin__io_finish(toulmin__io_spec *x) {
    if (x->spec_name) x->id = toulmin__make_id(x);
    if (!x->name || !x->spec_name || !x->id) { toulmin_spec_free(&x->base); return NULL; }
    return &x->base;
}

toulmin_spec *toulmin_in_spec_value(const char *name, toulmin_value *value) {
    toulmin__io_spec *x = toulmin__io_new(name, "in:", toulmin__in_validate);
    if (!x) { toulmin_value_release(value); return NULL; }
    x->value = value;
    return toulmin__io_finish(x);
}

toulmin_spec *toulmin_in_spec_path(const char *name, const char *const *path, size_t n_path) {
    toulmin__io_spec *x = toulmin__io_new(name, "in:", toulmin__in_validate);
    if (!x) return NULL;
    x->path = toulmin__copy_strs(path, n_path);
    x->n_path = x->path ? n_path : 0;
    if (n_path && !x->path) { toulmin_spec_free(&x->base); return NULL; }
    return toulmin__io_finish(x);
}

toulmin_spec *toulmin_out_spec(const char *name, const char *const *path, size_t n_path) {
    toulmin__io_spec *x = toulmin__io_new(name, "out:", toulmin__out_validate);
    if (!x) return NULL;
    x->path = toulmin__copy_strs(path, n_path);
    x->n_path = x->path ? n_path : 0;
    if (n_path && !x->path) { toulmin_spec_free(&x->base); return NULL; }
    return toulmin__io_finish(x);
}

toulmin_spec *toulmin_new_string_list_spec(const char *name, const char *const *items, size_t n) {
    toulmin__io_spec *x = toulmin__io_new(name, "", toulmin__list_validate);
    if (!x) return NULL;
    x->items = toulmin__copy_strs(items, n);
    x->n_items = x->items ? n : 0;
    if (n && !x->items) { toulmin_spec_free(&x->base); return NULL; }
    return toulmin__io_finish(x);
}

const char *const *toulmin_string_list_spec_items(const toulmin_spec *s, size_t *out_n) {
    if (!toulmin__is_list(s)) { if (out_n) *out_n = 0; return NULL; }
    const toulmin__io_spec *x = s->data;
    if (out_n) *out_n = x->n_items;
    static const char *const empty[1] = { NULL };
    return x->items ? (const char *const *)x->items : empty;
}

const char *toulmin_in_spec_name(const toulmin_spec *s) {
    return toulmin__is_in(s) ? ((const toulmin__io_spec *)s->data)->name : NULL;
}

const char *toulmin_out_spec_name(const toulmin_spec *s) {
    return toulmin__is_out(s) ? ((const toulmin__io_spec *)s->data)->name : NULL;
}

void toulmin_spec_free(toulmin_spec *s) {
    if (!s || !(toulmin__is_in(s) || toulmin__is_out(s) || toulmin__is_list(s))) return;
    toulmin__io_spec *x = s->data;
    for (size_t i = 0; i < x->n_path; i++) free(x->path[i]);
    free(x->path);
    for (size_t i = 0; i < x->n_items; i++) free(x->items[i]);
    free(x->items);
    toulmin_value_release(x->value);
    free(x->name);
    free(x->spec_name);
    free(x->id);
    free(x);
}
