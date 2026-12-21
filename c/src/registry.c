#define _POSIX_C_SOURCE 200809L   /* strdup, opendir — 전 .c 공통 규약 */

#include "internal.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

tangine_func_kind tangine_kind_of(const tangine_func_entry *e) {
    if (!e) return TANGINE_KIND_INVALID;
    if (e->rule && !e->do_fn) return TANGINE_KIND_RULE;
    if (e->do_fn && !e->rule) return TANGINE_KIND_DO;
    return TANGINE_KIND_INVALID;
}

const tangine_func_entry *tangine_registry_find(const tangine_registry *r, const char *name) {
    if (!r || !name) return NULL;
    for (size_t i = 0; i < r->n; i++)
        if (r->entries[i].name && strcmp(r->entries[i].name, name) == 0) return &r->entries[i];
    return NULL;
}

/* errors.Join 대응: NULL이 아닌 오류 메시지를 줄바꿈으로 잇는다. 모은 오류는 해제한다. */
typedef struct tangine__errs { tangine__buf b; size_t n; } tangine__errs;

static void tangine__errs_add(tangine__errs *es, tangine_error *e) {
    if (!e) return;
    const char *m = tangine_error_message(e);
    if (m[0] != '\0') {
        if (es->n++) tangine__buf_puts(&es->b, "\n");
        tangine__buf_puts(&es->b, m);
    }
    tangine_error_free(e);
}

static tangine_error *tangine__errs_join(tangine__errs *es) {
    tangine_error *e = NULL;
    if (es->b.failed) e = tangine_errorf("tangine: out of memory");
    else if (es->n) e = tangine_errorf("%s", es->b.data);
    free(es->b.data);
    return e;
}

static tangine_error *tangine__validate_entry(const tangine_func_entry *e) {
    tangine_func_kind kind = tangine_kind_of(e);
    if (kind == TANGINE_KIND_INVALID)
        return tangine_errorf("%s: set exactly one of rule (tangine_verdict_func) and do_fn (tangine_do_func)", e->name);
    tangine_usage u;
    tangine_error *err = tangine_parse_usage(e->usage ? e->usage : "", &u);
    if (err) return tangine_error_wrap(err, "%s", e->name);
    bool has_out = u.n_out > 0;
    tangine_usage_free(&u);
    if (kind == TANGINE_KIND_RULE && has_out) return tangine_errorf("%s: a rule has no out", e->name);
    return NULL;
}

static int tangine__cmp_entry_ptr(const void *a, const void *b) {
    const tangine_func_entry *x = *(const tangine_func_entry *const *)a;
    const tangine_func_entry *y = *(const tangine_func_entry *const *)b;
    return strcmp(x->name, y->name);
}

/* 이름 순으로 정렬한 항목 포인터 배열. */
static const tangine_func_entry **tangine__sorted_entries(const tangine_registry *r) {
    const tangine_func_entry **v = calloc(r->n ? r->n : 1, sizeof *v);
    if (!v) return NULL;
    for (size_t i = 0; i < r->n; i++) v[i] = &r->entries[i];
    qsort(v, r->n, sizeof *v, tangine__cmp_entry_ptr);
    return v;
}

tangine_error *tangine_registry_validate(const tangine_registry *r) {
    if (!r || r->n == 0) return NULL;
    const tangine_func_entry **sorted = tangine__sorted_entries(r);
    if (!sorted) return tangine_errorf("tangine: out of memory");
    tangine__errs es = {0};
    for (size_t i = 0; i < r->n; i++) tangine__errs_add(&es, tangine__validate_entry(sorted[i]));
    free(sorted);
    return tangine__errs_join(&es);
}

/* --- C 소스 훑기: static이 아닌 rule/do 서명 함수 이름 --- */

typedef struct tangine__names { char **v; size_t n, cap; } tangine__names;

static bool tangine__names_add(tangine__names *ns, const char *s, size_t len) {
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

static void tangine__names_free(tangine__names *ns) {
    for (size_t i = 0; i < ns->n; i++) free(ns->v[i]);
    free(ns->v);
}

/* 주석·문자열·문자 상수·전처리 줄을 공백으로 바꾼다. 닫히지 않은 주석·문자열은 false. */
static bool tangine__strip_c(char *s) {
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
static void tangine__squash(const char *s, size_t n, tangine__buf *out) {
    for (size_t i = 0; i < n; i++)
        if (!isspace((unsigned char)s[i])) tangine__buf_putn(out, &s[i], 1);
}

static bool tangine__is_ident_char(char c) { return isalnum((unsigned char)c) || c == '_'; }

/* 매개변수 하나에서 끝 이름을 떼고 공백을 지운 형. */
static void tangine__param_type(const char *s, size_t n, tangine__buf *out) {
    while (n && isspace((unsigned char)s[n - 1])) n--;
    size_t e = n;
    while (e && tangine__is_ident_char(s[e - 1])) e--;
    if (e < n) {                                       /* 끝이 식별자 */
        size_t k = e;
        while (k && isspace((unsigned char)s[k - 1])) k--;
        bool has_type_before = k > 0;
        if (has_type_before) n = e;                    /* 이름을 뗀다(앞에 형이 있을 때만) */
    }
    tangine__squash(s, n, out);
}

static const char *const tangine__do_params[] = { "tangine_context*", "tangine_spec*const*", "size_t", "void*" };
static const char *const tangine__rule_params[] = { "tangine_context*", "tangine_spec*const*", "size_t", "void*",
                                                    "double*", "void**" };

/* params 문자열이 기대한 형 목록과 같은가 */
static bool tangine__params_match(const char *p, size_t n, const char *const *want, size_t n_want) {
    size_t idx = 0, start = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i < n && p[i] != ',') continue;
        if (idx >= n_want) return false;
        tangine__buf t = {0};
        tangine__param_type(p + start, i - start, &t);
        bool ok = !t.failed && t.data && strcmp(t.data, want[idx]) == 0;
        free(t.data);
        if (!ok) return false;
        idx++;
        start = i + 1;
    }
    return idx == n_want;
}

/* 최상위 선언 머리(head) "ret name(params)"가 rule/do 서명이면 이름을 더한다. */
static bool tangine__check_head(const char *h, size_t n, tangine__names *out) {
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
    while (ns && tangine__is_ident_char(h[ns - 1])) ns--;
    if (ns == ne) return true;
    /* 형 앞부분: static이면 건너뛴다 */
    tangine__buf ret = {0};
    bool is_static = false;
    size_t i = 0;
    while (i < ns) {
        while (i < ns && isspace((unsigned char)h[i])) i++;
        size_t ws = i;
        while (i < ns && tangine__is_ident_char(h[i])) i++;
        if (i > ws) {
            size_t wl = i - ws;
            if (wl == 6 && strncmp(h + ws, "static", 6) == 0) { is_static = true; continue; }
            if ((wl == 6 && strncmp(h + ws, "extern", 6) == 0) || (wl == 6 && strncmp(h + ws, "inline", 6) == 0))
                continue;
            tangine__buf_putn(&ret, h + ws, wl);
        } else if (i < ns) {
            if (!isspace((unsigned char)h[i])) tangine__buf_putn(&ret, h + i, 1);
            i++;
        }
    }
    bool ok = true;
    if (!is_static && !ret.failed && ret.data) {
        const char *p = h + open + 1;
        size_t pn = n - 1 - (open + 1);
        bool is_do = strcmp(ret.data, "tangine_error*") == 0 &&
                     tangine__params_match(p, pn, tangine__do_params, 4);
        bool is_rule = strcmp(ret.data, "tangine_status") == 0 &&
                       tangine__params_match(p, pn, tangine__rule_params, 6);
        if (is_do || is_rule) ok = tangine__names_add(out, h + ns, ne - ns);
    }
    free(ret.data);
    return ok;
}

/* 한 파일을 훑는다. 괄호 짝이 맞지 않으면 오류. */
static tangine_error *tangine__scan_file(const char *path, tangine__names *out) {
    FILE *f = fopen(path, "rb");
    if (!f) return tangine_errorf("open %s: cannot read", path);
    tangine__buf b = {0};
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, f)) > 0) tangine__buf_putn(&b, chunk, got);
    fclose(f);
    if (b.failed) { free(b.data); return tangine_errorf("tangine: out of memory"); }
    char *s = b.data ? b.data : strdup("");
    if (!s) return tangine_errorf("tangine: out of memory");
    tangine_error *err = NULL;
    if (!tangine__strip_c(s)) {
        err = tangine_errorf("%s: unterminated comment or literal", path);
    } else {
        long depth = 0;
        size_t head = 0;
        for (size_t i = 0; s[i] && !err; i++) {
            char c = s[i];
            if (c == '{') {
                if (depth == 0 && !tangine__check_head(s + head, i - head, out))
                    err = tangine_errorf("tangine: out of memory");
                depth++;
            } else if (c == '}') {
                if (--depth < 0) break;
                if (depth == 0) head = i + 1;
            } else if (c == ';' && depth == 0) {
                head = i + 1;
            }
        }
        if (!err && depth != 0) err = tangine_errorf("%s: unbalanced braces", path);
    }
    free(s);
    return err;
}

static int tangine__cmp_cstr(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static bool tangine__ends_with(const char *s, const char *suf) {
    size_t a = strlen(s), b = strlen(suf);
    return a >= b && strcmp(s + a - b, suf) == 0;
}

/* scanRuleDoFuncs 대응: dir의 .c 파일(test_로 시작하는 파일과 디렉터리 제외), 이름 정렬. */
tangine_error *tangine__scan_rule_do_funcs(const char *dir, char ***out_names, size_t *out_n) {
    *out_names = NULL;
    *out_n = 0;
    DIR *d = opendir(dir);
    if (!d) return tangine_errorf("open %s: no such directory", dir);
    tangine__names ns = {0};
    tangine_error *err = NULL;
    struct dirent *de;
    while (!err && (de = readdir(d)) != NULL) {
        const char *n = de->d_name;
        if (!tangine__ends_with(n, ".c") || strncmp(n, "test_", 5) == 0) continue;
        size_t pl = strlen(dir) + 1 + strlen(n) + 1;
        char *p = malloc(pl);
        if (!p) { err = tangine_errorf("tangine: out of memory"); break; }
        snprintf(p, pl, "%s/%s", dir, n);
        struct stat st;
        if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) err = tangine__scan_file(p, &ns);
        free(p);
    }
    closedir(d);
    if (err) { tangine__names_free(&ns); return err; }
    if (ns.n) qsort(ns.v, ns.n, sizeof *ns.v, tangine__cmp_cstr);
    *out_names = ns.v;
    *out_n = ns.n;
    return NULL;
}

/* 등록 이름(Go 식별자) → snake_case. 약어를 한 덩어리로 본다(VerifyOTP → verify_otp, IsIPInList → is_ip_in_list). */
char *tangine__snake(const char *name) {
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
static bool tangine__sym_matches(const char *sym, const char *snake) {
    size_t a = strlen(sym), b = strlen(snake);
    if (a == b) return strcmp(sym, snake) == 0;
    return a > b && sym[a - b - 1] == '_' && strcmp(sym + a - b, snake) == 0;
}

tangine_error *tangine_registry_check(const tangine_registry *r, const char *dir) {
    char **declared;
    size_t n_decl;
    tangine_error *err = tangine__scan_rule_do_funcs(dir, &declared, &n_decl);
    if (err) return err;
    tangine_registry empty = {0};
    if (!r) r = &empty;
    const tangine_func_entry **sorted = tangine__sorted_entries(r);
    char **snakes = calloc(r->n ? r->n : 1, sizeof *snakes);
    bool *used = calloc(r->n ? r->n : 1, sizeof *used);
    tangine__errs es = {0};
    if (!sorted || !snakes || !used) {
        tangine__errs_add(&es, tangine_errorf("tangine: out of memory"));
    } else {
        tangine__errs_add(&es, tangine_registry_validate(r));
        for (size_t i = 0; i < r->n; i++) {
            snakes[i] = tangine__snake(sorted[i]->name);
            if (!snakes[i]) es.b.failed = true;
        }
        /* 심볼마다 가장 긴(가장 구체적인) 등록 이름 하나에 맞춘다 */
        for (size_t d = 0; d < n_decl; d++) {
            size_t best = r->n, best_len = 0;
            for (size_t i = 0; i < r->n; i++) {
                if (!snakes[i] || !tangine__sym_matches(declared[d], snakes[i])) continue;
                size_t l = strlen(snakes[i]);
                if (best == r->n || l > best_len) { best = i; best_len = l; }
            }
            if (best == r->n)
                tangine__errs_add(&es, tangine_errorf("%s: exported rule/do func is missing from Funcs", declared[d]));
            else
                used[best] = true;
        }
        for (size_t i = 0; i < r->n; i++)
            if (!used[i])
                tangine__errs_add(&es, tangine_errorf("%s: in Funcs but not an exported rule/do func of %s",
                                                      sorted[i]->name, dir));
    }
    if (snakes) for (size_t i = 0; i < r->n; i++) free(snakes[i]);
    free(snakes);
    free(used);
    free(sorted);
    for (size_t i = 0; i < n_decl; i++) free(declared[i]);
    free(declared);
    return tangine__errs_join(&es);
}
