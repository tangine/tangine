#define _POSIX_C_SOURCE 200809L   /* strdup, opendir — 전 .c 공통 규약 */

#include "internal.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

toulmin_func_kind toulmin_kind_of(const toulmin_func_entry *e) {
    if (!e) return TOULMIN_KIND_INVALID;
    if (e->rule && !e->do_fn) return TOULMIN_KIND_RULE;
    if (e->do_fn && !e->rule) return TOULMIN_KIND_DO;
    return TOULMIN_KIND_INVALID;
}

const toulmin_func_entry *toulmin_registry_find(const toulmin_registry *r, const char *name) {
    if (!r || !name) return NULL;
    for (size_t i = 0; i < r->n; i++)
        if (r->entries[i].name && strcmp(r->entries[i].name, name) == 0) return &r->entries[i];
    return NULL;
}

/* errors.Join 대응: NULL이 아닌 오류 메시지를 줄바꿈으로 잇는다. 모은 오류는 해제한다. */
typedef struct toulmin__errs { toulmin__buf b; size_t n; } toulmin__errs;

static void toulmin__errs_add(toulmin__errs *es, toulmin_error *e) {
    if (!e) return;
    const char *m = toulmin_error_message(e);
    if (m[0] != '\0') {
        if (es->n++) toulmin__buf_puts(&es->b, "\n");
        toulmin__buf_puts(&es->b, m);
    }
    toulmin_error_free(e);
}

static toulmin_error *toulmin__errs_join(toulmin__errs *es) {
    toulmin_error *e = NULL;
    if (es->b.failed) e = toulmin_errorf("toulmin: out of memory");
    else if (es->n) e = toulmin_errorf("%s", es->b.data);
    free(es->b.data);
    return e;
}

static toulmin_error *toulmin__validate_entry(const toulmin_func_entry *e) {
    toulmin_func_kind kind = toulmin_kind_of(e);
    if (kind == TOULMIN_KIND_INVALID)
        return toulmin_errorf("%s: set exactly one of rule (toulmin_verdict_func) and do_fn (toulmin_do_func)", e->name);
    toulmin_usage u;
    toulmin_error *err = toulmin_parse_usage(e->usage ? e->usage : "", &u);
    if (err) return toulmin_error_wrap(err, "%s", e->name);
    bool has_out = u.n_out > 0;
    toulmin_usage_free(&u);
    if (kind == TOULMIN_KIND_RULE && has_out) return toulmin_errorf("%s: a rule has no out", e->name);
    return NULL;
}

static int toulmin__cmp_entry_ptr(const void *a, const void *b) {
    const toulmin_func_entry *x = *(const toulmin_func_entry *const *)a;
    const toulmin_func_entry *y = *(const toulmin_func_entry *const *)b;
    return strcmp(x->name, y->name);
}

/* 이름 순으로 정렬한 항목 포인터 배열. */
static const toulmin_func_entry **toulmin__sorted_entries(const toulmin_registry *r) {
    const toulmin_func_entry **v = calloc(r->n ? r->n : 1, sizeof *v);
    if (!v) return NULL;
    for (size_t i = 0; i < r->n; i++) v[i] = &r->entries[i];
    qsort(v, r->n, sizeof *v, toulmin__cmp_entry_ptr);
    return v;
}

toulmin_error *toulmin_registry_validate(const toulmin_registry *r) {
    if (!r || r->n == 0) return NULL;
    const toulmin_func_entry **sorted = toulmin__sorted_entries(r);
    if (!sorted) return toulmin_errorf("toulmin: out of memory");
    toulmin__errs es = {0};
    for (size_t i = 0; i < r->n; i++) toulmin__errs_add(&es, toulmin__validate_entry(sorted[i]));
    free(sorted);
    return toulmin__errs_join(&es);
}

/* --- C 소스 훑기: static이 아닌 rule/do 서명 함수 이름 --- */

typedef struct toulmin__names { char **v; size_t n, cap; } toulmin__names;

static bool toulmin__names_add(toulmin__names *ns, const char *s, size_t len) {
    if (ns->n == ns->cap) {
        size_t nc = ns->cap ? ns->cap * 2 : 8;
        char **g = realloc(ns->v, nc * sizeof *g);
        if (!g) return false;
        ns->v = g;
        ns->cap = nc;
    }
    char *c = malloc(len + 1);
    if (!c) return false;
    memcpy(c, s, len);
    c[len] = '\0';
    ns->v[ns->n++] = c;
    return true;
}

static void toulmin__names_free(toulmin__names *ns) {
    for (size_t i = 0; i < ns->n; i++) free(ns->v[i]);
    free(ns->v);
}

/* 주석·문자열·문자 상수·전처리 줄을 공백으로 바꾼다. 닫히지 않은 주석·문자열은 false. */
static bool toulmin__strip_c(char *s) {
    size_t i = 0, n = strlen(s);
    bool line_start = true;
    while (i < n) {
        char c = s[i];
        if (line_start && (c == ' ' || c == '\t')) { i++; continue; }
        if (line_start && c == '#') {           /* 전처리 줄(\ 이어짐 포함) */
            while (i < n && s[i] != '\n') {
                if (s[i] == '\\' && i + 1 < n && s[i + 1] == '\n') { s[i] = ' '; s[i + 1] = ' '; i += 2; continue; }
                s[i++] = ' ';
            }
            continue;
        }
        line_start = false;
        if (c == '/' && i + 1 < n && s[i + 1] == '/') {
            while (i < n && s[i] != '\n') s[i++] = ' ';
            continue;
        }
        if (c == '/' && i + 1 < n && s[i + 1] == '*') {
            s[i] = s[i + 1] = ' ';
            i += 2;
            while (i + 1 < n && !(s[i] == '*' && s[i + 1] == '/')) { if (s[i] != '\n') s[i] = ' '; i++; }
            if (i + 1 >= n) return false;
            s[i] = s[i + 1] = ' ';
            i += 2;
            continue;
        }
        if (c == '"' || c == '\'') {
            s[i++] = ' ';
            while (i < n && s[i] != c && s[i] != '\n') {
                if (s[i] == '\\' && i + 1 < n) s[i++] = ' ';
                s[i++] = ' ';
            }
            if (i >= n || s[i] != c) return false;
            s[i++] = ' ';
            continue;
        }
        if (c == '\n') line_start = true;
        i++;
    }
    return true;
}

/* 공백을 모두 지운 꼴 */
static void toulmin__squash(const char *s, size_t n, toulmin__buf *out) {
    for (size_t i = 0; i < n; i++)
        if (!isspace((unsigned char)s[i])) toulmin__buf_putn(out, &s[i], 1);
}

static bool toulmin__is_ident_char(char c) { return isalnum((unsigned char)c) || c == '_'; }

/* 매개변수 하나에서 끝 이름을 떼고 공백을 지운 형. */
static void toulmin__param_type(const char *s, size_t n, toulmin__buf *out) {
    while (n && isspace((unsigned char)s[n - 1])) n--;
    size_t e = n;
    while (e && toulmin__is_ident_char(s[e - 1])) e--;
    if (e < n) {                                       /* 끝이 식별자 */
        size_t k = e;
        while (k && isspace((unsigned char)s[k - 1])) k--;
        bool has_type_before = k > 0;
        if (has_type_before) n = e;                    /* 이름을 뗀다(앞에 형이 있을 때만) */
    }
    toulmin__squash(s, n, out);
}

static const char *const toulmin__do_params[] = { "toulmin_context*", "toulmin_spec*const*", "size_t", "void*" };
static const char *const toulmin__rule_params[] = { "toulmin_context*", "toulmin_spec*const*", "size_t", "void*",
                                                    "double*", "void**" };

/* params 문자열이 기대한 형 목록과 같은가 */
static bool toulmin__params_match(const char *p, size_t n, const char *const *want, size_t n_want) {
    size_t idx = 0, start = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i < n && p[i] != ',') continue;
        if (idx >= n_want) return false;
        toulmin__buf t = {0};
        toulmin__param_type(p + start, i - start, &t);
        bool ok = !t.failed && t.data && strcmp(t.data, want[idx]) == 0;
        free(t.data);
        if (!ok) return false;
        idx++;
        start = i + 1;
    }
    return idx == n_want;
}

/* 최상위 선언 머리(head) "ret name(params)"가 rule/do 서명이면 이름을 더한다. */
static bool toulmin__check_head(const char *h, size_t n, toulmin__names *out) {
    while (n && isspace((unsigned char)h[n - 1])) n--;
    if (n == 0 || h[n - 1] != ')') return true;
    if (memchr(h, '=', n)) return true;
    /* 짝이 맞는 '(' */
    size_t depth = 0, open = n;
    for (size_t i = n; i-- > 0;) {
        if (h[i] == ')') depth++;
        else if (h[i] == '(' && --depth == 0) { open = i; break; }
    }
    if (open == n) return true;
    size_t ne = open;
    while (ne && isspace((unsigned char)h[ne - 1])) ne--;
    size_t ns = ne;
    while (ns && toulmin__is_ident_char(h[ns - 1])) ns--;
    if (ns == ne) return true;
    /* 형 앞부분: static이면 건너뛴다 */
    toulmin__buf ret = {0};
    bool is_static = false;
    size_t i = 0;
    while (i < ns) {
        while (i < ns && isspace((unsigned char)h[i])) i++;
        size_t ws = i;
        while (i < ns && toulmin__is_ident_char(h[i])) i++;
        if (i > ws) {
            size_t wl = i - ws;
            if (wl == 6 && strncmp(h + ws, "static", 6) == 0) { is_static = true; continue; }
            if ((wl == 6 && strncmp(h + ws, "extern", 6) == 0) || (wl == 6 && strncmp(h + ws, "inline", 6) == 0))
                continue;
            toulmin__buf_putn(&ret, h + ws, wl);
        } else if (i < ns) {
            if (!isspace((unsigned char)h[i])) toulmin__buf_putn(&ret, h + i, 1);
            i++;
        }
    }
    bool ok = true;
    if (!is_static && !ret.failed && ret.data) {
        const char *p = h + open + 1;
        size_t pn = n - 1 - (open + 1);
        bool is_do = strcmp(ret.data, "toulmin_error*") == 0 &&
                     toulmin__params_match(p, pn, toulmin__do_params, 4);
        bool is_rule = strcmp(ret.data, "toulmin_status") == 0 &&
                       toulmin__params_match(p, pn, toulmin__rule_params, 6);
        if (is_do || is_rule) ok = toulmin__names_add(out, h + ns, ne - ns);
    }
    free(ret.data);
    return ok;
}

/* 한 파일을 훑는다. 괄호 짝이 맞지 않으면 오류. */
static toulmin_error *toulmin__scan_file(const char *path, toulmin__names *out) {
    FILE *f = fopen(path, "rb");
    if (!f) return toulmin_errorf("open %s: cannot read", path);
    toulmin__buf b = {0};
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, f)) > 0) toulmin__buf_putn(&b, chunk, got);
    fclose(f);
    if (b.failed) { free(b.data); return toulmin_errorf("toulmin: out of memory"); }
    char *s = b.data ? b.data : strdup("");
    if (!s) return toulmin_errorf("toulmin: out of memory");
    toulmin_error *err = NULL;
    if (!toulmin__strip_c(s)) {
        err = toulmin_errorf("%s: unterminated comment or literal", path);
    } else {
        long depth = 0;
        size_t head = 0;
        for (size_t i = 0; s[i] && !err; i++) {
            char c = s[i];
            if (c == '{') {
                if (depth == 0 && !toulmin__check_head(s + head, i - head, out))
                    err = toulmin_errorf("toulmin: out of memory");
                depth++;
            } else if (c == '}') {
                if (--depth < 0) break;
                if (depth == 0) head = i + 1;
            } else if (c == ';' && depth == 0) {
                head = i + 1;
            }
        }
        if (!err && depth != 0) err = toulmin_errorf("%s: unbalanced braces", path);
    }
    free(s);
    return err;
}

static int toulmin__cmp_cstr(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static bool toulmin__ends_with(const char *s, const char *suf) {
    size_t a = strlen(s), b = strlen(suf);
    return a >= b && strcmp(s + a - b, suf) == 0;
}

/* scanRuleDoFuncs 대응: dir의 .c 파일(test_로 시작하는 파일과 디렉터리 제외), 이름 정렬. */
toulmin_error *toulmin__scan_rule_do_funcs(const char *dir, char ***out_names, size_t *out_n) {
    *out_names = NULL;
    *out_n = 0;
    DIR *d = opendir(dir);
    if (!d) return toulmin_errorf("open %s: no such directory", dir);
    toulmin__names ns = {0};
    toulmin_error *err = NULL;
    struct dirent *de;
    while (!err && (de = readdir(d)) != NULL) {
        const char *n = de->d_name;
        if (!toulmin__ends_with(n, ".c") || strncmp(n, "test_", 5) == 0) continue;
        size_t pl = strlen(dir) + 1 + strlen(n) + 1;
        char *p = malloc(pl);
        if (!p) { err = toulmin_errorf("toulmin: out of memory"); break; }
        snprintf(p, pl, "%s/%s", dir, n);
        struct stat st;
        if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) err = toulmin__scan_file(p, &ns);
        free(p);
    }
    closedir(d);
    if (err) { toulmin__names_free(&ns); return err; }
    if (ns.n) qsort(ns.v, ns.n, sizeof *ns.v, toulmin__cmp_cstr);
    *out_names = ns.v;
    *out_n = ns.n;
    return NULL;
}

/* 등록 이름(Go 식별자) → snake_case. 약어를 한 덩어리로 본다(VerifyOTP → verify_otp, IsIPInList → is_ip_in_list). */
char *toulmin__snake(const char *name) {
    size_t n = strlen(name);
    char *s = malloc(n * 2 + 1);
    if (!s) return NULL;
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)name[i];
        if (isupper(c) && i > 0) {
            unsigned char p = (unsigned char)name[i - 1];
            unsigned char nx = (unsigned char)name[i + 1];
            if (islower(p) || isdigit(p) || (isupper(p) && islower(nx))) s[k++] = '_';
        }
        s[k++] = (char)tolower(c);
    }
    s[k] = '\0';
    return s;
}

/* 심볼이 등록 이름에 맞는가: sym == snake 또는 sym이 "_" + snake로 끝남. */
static bool toulmin__sym_matches(const char *sym, const char *snake) {
    size_t a = strlen(sym), b = strlen(snake);
    if (a == b) return strcmp(sym, snake) == 0;
    return a > b && sym[a - b - 1] == '_' && strcmp(sym + a - b, snake) == 0;
}

toulmin_error *toulmin_registry_check(const toulmin_registry *r, const char *dir) {
    char **declared;
    size_t n_decl;
    toulmin_error *err = toulmin__scan_rule_do_funcs(dir, &declared, &n_decl);
    if (err) return err;
    toulmin_registry empty = {0};
    if (!r) r = &empty;
    const toulmin_func_entry **sorted = toulmin__sorted_entries(r);
    char **snakes = calloc(r->n ? r->n : 1, sizeof *snakes);
    bool *used = calloc(r->n ? r->n : 1, sizeof *used);
    toulmin__errs es = {0};
    if (!sorted || !snakes || !used) {
        toulmin__errs_add(&es, toulmin_errorf("toulmin: out of memory"));
    } else {
        toulmin__errs_add(&es, toulmin_registry_validate(r));
        for (size_t i = 0; i < r->n; i++) {
            snakes[i] = toulmin__snake(sorted[i]->name);
            if (!snakes[i]) es.b.failed = true;
        }
        /* 심볼마다 가장 긴(가장 구체적인) 등록 이름 하나에 맞춘다 */
        for (size_t d = 0; d < n_decl; d++) {
            size_t best = r->n, best_len = 0;
            for (size_t i = 0; i < r->n; i++) {
                if (!snakes[i] || !toulmin__sym_matches(declared[d], snakes[i])) continue;
                size_t l = strlen(snakes[i]);
                if (best == r->n || l > best_len) { best = i; best_len = l; }
            }
            if (best == r->n)
                toulmin__errs_add(&es, toulmin_errorf("%s: exported rule/do func is missing from Funcs", declared[d]));
            else
                used[best] = true;
        }
        for (size_t i = 0; i < r->n; i++)
            if (!used[i])
                toulmin__errs_add(&es, toulmin_errorf("%s: in Funcs but not an exported rule/do func of %s",
                                                      sorted[i]->name, dir));
    }
    if (snakes) for (size_t i = 0; i < r->n; i++) free(snakes[i]);
    free(snakes);
    free(used);
    free(sorted);
    for (size_t i = 0; i < n_decl; i++) free(declared[i]);
    free(declared);
    return toulmin__errs_join(&es);
}
