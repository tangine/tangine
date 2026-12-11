#define _POSIX_C_SOURCE 200809L   /* strdup — 전 .c 공통 규약 */

#include "internal.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* ParseUsage. libyaml을 쓰지 않으므로 Usage에 필요한 YAML 부분집합만 읽는다:
   블록 맵(들여쓰기), 블록 목록("- "), 흐름 맵 {…}·흐름 목록 […](한 줄), 일반·큰따옴표·작은따옴표 스칼라,
   # 주석. 여러 줄 스칼라, 앵커·별칭·태그, 블록 스칼라(|, >)는 YAML 오류로 돌려준다. */

enum { Y_SCALAR, Y_MAP, Y_SEQ };

typedef struct ynode {
    int            kind;
    char          *value;      /* 스칼라 값 */
    struct ynode **items;      /* 맵: 키, 값 번갈아 / 목록: 항목 */
    size_t         n, cap;
} ynode;

static void ynode_free(ynode *y) {
    if (!y) return;
    for (size_t i = 0; i < y->n; i++) ynode_free(y->items[i]);
    free(y->items);
    free(y->value);
    free(y);
}

static ynode *ynode_new(int kind) {
    ynode *y = calloc(1, sizeof *y);
    if (y) y->kind = kind;
    return y;
}

static ynode *ynode_scalar(const char *s, size_t n) {
    ynode *y = ynode_new(Y_SCALAR);
    if (!y) return NULL;
    y->value = malloc(n + 1);
    if (!y->value) { free(y); return NULL; }
    memcpy(y->value, s, n);
    y->value[n] = '\0';
    return y;
}

static bool ynode_push(ynode *y, ynode *item) {
    if (!item) return false;
    if (y->n == y->cap) {
        size_t nc = y->cap ? y->cap * 2 : 4;
        ynode **g = realloc(y->items, nc * sizeof *g);
        if (!g) { ynode_free(item); return false; }
        y->items = g;
        y->cap = nc;
    }
    y->items[y->n++] = item;
    return true;
}

typedef struct yline { size_t indent; const char *text; size_t len; int lineno; } yline;

typedef struct yparser {
    yline         *lines;
    size_t         n, idx;
    toulmin_error *err;
} yparser;

static void yfail(yparser *p, int lineno, const char *what) {
    if (!p->err) p->err = toulmin_errorf("usage: yaml: line %d: %s", lineno, what);
}

/* 줄 나누기 + 주석 떼기 + 빈 줄 건너뛰기. 들여쓰기 탭은 오류. */
static bool ysplit(yparser *p, const char *s) {
    size_t cap = 0;
    int lineno = 0;
    const char *ls = s;
    while (*ls) {
        lineno++;
        const char *le = strchr(ls, '\n');
        if (!le) le = ls + strlen(ls);
        size_t ind = 0;
        while (ls + ind < le && ls[ind] == ' ') ind++;
        const char *t = ls + ind;
        if (t < le && *t == '\t') { yfail(p, lineno, "found character that cannot start any token"); return false; }
        /* 주석: 따옴표 밖, 줄 머리 또는 공백 뒤의 # */
        size_t len = 0;
        char q = 0;
        for (const char *c = t; c < le; c++) {
            if (q) {
                if (q == '"' && *c == '\\' && c + 1 < le) { c++; continue; }
                if (*c == q) q = 0;
            } else if (*c == '"' || *c == '\'') {
                if (c == t || c[-1] == ' ' || c[-1] == '{' || c[-1] == '[' || c[-1] == ',' || c[-1] == ':') q = *c;
            } else if (*c == '#' && (c == t || c[-1] == ' ' || c[-1] == '\t')) {
                break;
            }
            len = (size_t)(c - t) + 1;
        }
        while (len && (t[len - 1] == ' ' || t[len - 1] == '\t' || t[len - 1] == '\r')) len--;
        if (len) {
            if (p->n == cap) {
                size_t nc = cap ? cap * 2 : 16;
                yline *g = realloc(p->lines, nc * sizeof *g);
                if (!g) { p->err = toulmin_errorf("toulmin: out of memory"); return false; }
                p->lines = g;
                cap = nc;
            }
            p->lines[p->n++] = (yline){ ind, t, len, lineno };
        }
        ls = *le ? le + 1 : le;
    }
    return true;
}

/* 따옴표 스칼라를 읽는다. s[*i]는 여는 따옴표. 실패 시 NULL. */
static ynode *yquoted(yparser *p, const char *s, size_t n, size_t *i, int lineno) {
    char q = s[*i];
    toulmin__buf b = {0};
    toulmin__buf_puts(&b, "");
    size_t k = *i + 1;
    for (;;) {
        if (k >= n) { free(b.data); yfail(p, lineno, "found unexpected end of stream"); return NULL; }
        char c = s[k];
        if (q == '\'' && c == '\'') {
            if (k + 1 < n && s[k + 1] == '\'') { toulmin__buf_putn(&b, "'", 1); k += 2; continue; }
            break;
        }
        if (q == '"' && c == '"') break;
        if (q == '"' && c == '\\' && k + 1 < n) {
            char e = s[k + 1], out;
            switch (e) {
            case 'n': out = '\n'; break;
            case 't': out = '\t'; break;
            case 'r': out = '\r'; break;
            case '0': out = '\0'; break;
            case '"': case '\\': case '/': case ' ': out = e; break;
            default: free(b.data); yfail(p, lineno, "found unknown escape character while parsing a quoted scalar"); return NULL;
            }
            toulmin__buf_putn(&b, &out, 1);
            k += 2;
            continue;
        }
        toulmin__buf_putn(&b, &c, 1);
        k++;
    }
    *i = k + 1;
    if (b.failed) { free(b.data); p->err = toulmin_errorf("toulmin: out of memory"); return NULL; }
    ynode *y = ynode_scalar(b.data, b.len);
    free(b.data);
    return y;
}

static void yskip_ws(const char *s, size_t n, size_t *i) {
    while (*i < n && (s[*i] == ' ' || s[*i] == '\t')) (*i)++;
}

static bool yindicator(char c) {
    return c == '&' || c == '*' || c == '!' || c == '|' || c == '>' || c == '%' || c == '@' || c == '`';
}

static ynode *yflow(yparser *p, const char *s, size_t n, size_t *i, int lineno, bool in_flow);

/* 흐름 맵·목록의 본문. s[*i]는 '{' 또는 '['. */
static ynode *yflow_collection(yparser *p, const char *s, size_t n, size_t *i, int lineno) {
    bool is_map = s[*i] == '{';
    char close = is_map ? '}' : ']';
    ynode *y = ynode_new(is_map ? Y_MAP : Y_SEQ);
    if (!y) { p->err = toulmin_errorf("toulmin: out of memory"); return NULL; }
    (*i)++;
    for (;;) {
        yskip_ws(s, n, i);
        if (*i >= n) { yfail(p, lineno, is_map ? "did not find expected ',' or '}'" : "did not find expected ',' or ']'"); break; }
        if (s[*i] == close) { (*i)++; return y; }
        ynode *k = yflow(p, s, n, i, lineno, true);
        if (!k) break;
        yskip_ws(s, n, i);
        if (is_map) {
            ynode *v;
            if (*i < n && s[*i] == ':') {
                (*i)++;
                yskip_ws(s, n, i);
                if (*i < n && (s[*i] == ',' || s[*i] == '}')) v = ynode_scalar("", 0);
                else v = yflow(p, s, n, i, lineno, true);
            } else {
                v = ynode_scalar("", 0);
            }
            if (!ynode_push(y, k) || !ynode_push(y, v)) { if (!p->err) p->err = toulmin_errorf("toulmin: out of memory"); break; }
        } else if (!ynode_push(y, k)) {
            if (!p->err) p->err = toulmin_errorf("toulmin: out of memory");
            break;
        }
        yskip_ws(s, n, i);
        if (*i < n && s[*i] == ',') { (*i)++; continue; }
        if (*i < n && s[*i] == close) { (*i)++; return y; }
        yfail(p, lineno, is_map ? "did not find expected ',' or '}'" : "did not find expected ',' or ']'");
        break;
    }
    ynode_free(y);
    return NULL;
}

/* 흐름 값 하나: 맵·목록·따옴표·일반 스칼라. in_flow면 일반 스칼라가 , ] } ": "에서 끝난다. */
static ynode *yflow(yparser *p, const char *s, size_t n, size_t *i, int lineno, bool in_flow) {
    yskip_ws(s, n, i);
    if (*i >= n) return ynode_scalar("", 0);
    char c = s[*i];
    if (c == '{' || c == '[') return yflow_collection(p, s, n, i, lineno);
    if (c == '"' || c == '\'') return yquoted(p, s, n, i, lineno);
    if (yindicator(c) || (in_flow && (c == ']' || c == '}' || c == ','))) {
        yfail(p, lineno, "did not find expected node content");
        return NULL;
    }
    size_t st = *i, e = *i;
    if (!in_flow) {
        e = n;
    } else {
        while (e < n && s[e] != ',' && s[e] != ']' && s[e] != '}' &&
               !(s[e] == ':' && (e + 1 >= n || s[e + 1] == ' ' || s[e + 1] == ',' || s[e + 1] == '}' || s[e + 1] == ']')))
            e++;
    }
    *i = e;
    while (e > st && (s[e - 1] == ' ' || s[e - 1] == '\t')) e--;
    ynode *y = ynode_scalar(s + st, e - st);
    if (!y) p->err = toulmin_errorf("toulmin: out of memory");
    return y;
}

/* 한 줄 전체를 흐름 값으로 읽는다(뒤에 남는 것이 있으면 오류). */
static ynode *yflow_full(yparser *p, const char *s, size_t n, int lineno) {
    size_t i = 0;
    ynode *y = yflow(p, s, n, &i, lineno, false);
    if (!y) return NULL;
    yskip_ws(s, n, &i);
    if (i < n) {
        ynode_free(y);
        yfail(p, lineno, "did not find expected <document end>");
        return NULL;
    }
    return y;
}

/* 줄이 블록 맵 키로 시작하면 키 노드와 값 시작 위치를 준다. */
static bool ykey(yparser *p, const yline *l, ynode **key, size_t *vstart) {
    const char *s = l->text;
    size_t n = l->len, i = 0;
    *key = NULL;
    if (s[0] == '{' || s[0] == '[') return false;
    if (s[0] == '"' || s[0] == '\'') {
        yparser probe = { 0 };
        ynode *k = yquoted(&probe, s, n, &i, l->lineno);
        if (!k) { toulmin_error_free(probe.err); return false; }
        yskip_ws(s, n, &i);
        if (i < n && s[i] == ':' && (i + 1 == n || s[i + 1] == ' ')) {
            *key = k;
            *vstart = i + 1;
            return true;
        }
        ynode_free(k);
        return false;
    }
    for (i = 0; i < n; i++) {
        if (s[i] == ':' && (i + 1 == n || s[i + 1] == ' ')) {
            size_t e = i;
            while (e && s[e - 1] == ' ') e--;
            *key = ynode_scalar(s, e);
            if (!*key) { p->err = toulmin_errorf("toulmin: out of memory"); return false; }
            *vstart = i + 1;
            return true;
        }
    }
    return false;
}

static bool yis_seq_item(const yline *l) {
    return l->text[0] == '-' && (l->len == 1 || l->text[1] == ' ');
}

static ynode *yblock(yparser *p);

/* 키 다음 값: 같은 줄 나머지가 있으면 흐름 값, 없으면 더 깊은 블록(또는 같은 들여쓰기의 목록), 아니면 빈 스칼라. */
static ynode *yvalue_after(yparser *p, const yline *l, size_t vstart, size_t parent_indent, bool allow_same_seq) {
    size_t i = vstart;
    yskip_ws(l->text, l->len, &i);
    if (i < l->len) return yflow_full(p, l->text + i, l->len - i, l->lineno);
    if (p->idx < p->n) {
        const yline *nx = &p->lines[p->idx];
        if (nx->indent > parent_indent || (allow_same_seq && nx->indent == parent_indent && yis_seq_item(nx)))
            return yblock(p);
    }
    ynode *y = ynode_scalar("", 0);
    if (!y) p->err = toulmin_errorf("toulmin: out of memory");
    return y;
}

static ynode *yblock(yparser *p) {
    const yline *first = &p->lines[p->idx];
    size_t ind = first->indent;
    if (yis_seq_item(first)) {
        ynode *y = ynode_new(Y_SEQ);
        if (!y) { p->err = toulmin_errorf("toulmin: out of memory"); return NULL; }
        while (p->idx < p->n && p->lines[p->idx].indent == ind && yis_seq_item(&p->lines[p->idx])) {
            const yline *l = &p->lines[p->idx++];
            if (!ynode_push(y, yvalue_after(p, l, 1, ind, false)) || p->err) {
                if (!p->err) p->err = toulmin_errorf("toulmin: out of memory");
                ynode_free(y);
                return NULL;
            }
        }
        return y;
    }
    ynode *key;
    size_t vstart;
    if (!ykey(p, first, &key, &vstart)) {
        if (p->err) return NULL;
        p->idx++;
        if (p->idx < p->n && p->lines[p->idx].indent > ind) {
            yfail(p, p->lines[p->idx].lineno, "mapping values are not allowed in this context");
            return NULL;
        }
        return yflow_full(p, first->text, first->len, first->lineno);
    }
    ynode *y = ynode_new(Y_MAP);
    if (!y) { ynode_free(key); p->err = toulmin_errorf("toulmin: out of memory"); return NULL; }
    for (;;) {
        const yline *l = &p->lines[p->idx++];
        ynode *v = yvalue_after(p, l, vstart, ind, true);
        if (!v) ynode_free(key);
        if (!v || !ynode_push(y, key) || !ynode_push(y, v)) {
            if (!p->err) p->err = toulmin_errorf("toulmin: out of memory");
            ynode_free(y);
            return NULL;
        }
        if (p->idx >= p->n || p->lines[p->idx].indent < ind) return y;
        const yline *nl = &p->lines[p->idx];
        if (nl->indent > ind) { yfail(p, nl->lineno, "mapping values are not allowed in this context"); break; }
        if (!ykey(p, nl, &key, &vstart)) {
            if (!p->err) yfail(p, nl->lineno, "could not find expected ':'");
            break;
        }
    }
    ynode_free(y);
    return NULL;
}

/* --- Usage --- */

static void toulmin__params_free(toulmin_param *ps, size_t n) {
    for (size_t i = 0; i < n; i++) { free(ps[i].name); free(ps[i].type); }
    free(ps);
}

void toulmin_usage_free(toulmin_usage *u) {
    if (!u) return;
    toulmin__params_free(u->in, u->n_in);
    toulmin__params_free(u->out, u->n_out);
    memset(u, 0, sizeof *u);
}

static bool toulmin__is_kebab(const char *s) {
    /* ^[a-z][a-z0-9]*(-[a-z0-9]+)*$ */
    if (!(*s >= 'a' && *s <= 'z')) return false;
    for (const char *c = s + 1; *c; c++) {
        if (*c == '-') {
            if (!((c[1] >= 'a' && c[1] <= 'z') || (c[1] >= '0' && c[1] <= '9'))) return false;
        } else if (!((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9'))) {
            return false;
        }
    }
    return true;
}

toulmin_error *toulmin__validate_param(const char *section, const char *name, const char *type) {
    bool wild = strcmp(name, TOULMIN_WILDCARD_NAME) == 0;
    if (wild && strcmp(section, "in") != 0)
        return toulmin_errorf("name \"%s\" (any input name) is allowed only in in:", TOULMIN_WILDCARD_NAME);
    if (!wild && !toulmin__is_kebab(name)) return toulmin_errorf("name must be lowercase kebab-case");
    if (!toulmin__is_type_expr(type)) return toulmin_errorf("type \"%s\" is not a Go type", type);
    return NULL;
}

static toulmin_error *toulmin__parse_params(const char *section, const ynode *node,
                                            toulmin_param **out, size_t *out_n) {
    *out = NULL;
    *out_n = 0;
    if (node->kind != Y_MAP) return toulmin_errorf("usage: %s must be a map of name: type", section);
    size_t cnt = node->n / 2;
    toulmin_param *ps = calloc(cnt ? cnt : 1, sizeof *ps);
    if (!ps) return toulmin_errorf("toulmin: out of memory");
    size_t n = 0;
    bool wild = false;
    for (size_t i = 0; i + 1 < node->n; i += 2) {
        const ynode *k = node->items[i], *v = node->items[i + 1];
        const char *kv = k->kind == Y_SCALAR ? k->value : "";
        toulmin_error *e = NULL;
        if (v->kind != Y_SCALAR) {
            e = toulmin_errorf("usage: %s.%s: type must be a string (quote types like \"[]T\" or \"*T\")", section, kv);
        } else {
            for (size_t j = 0; j < n && !e; j++)
                if (strcmp(ps[j].name, kv) == 0) e = toulmin_errorf("usage: %s.%s: duplicate name", section, kv);
            if (!e) {
                toulmin_error *pe = toulmin__validate_param(section, kv, v->value);
                if (pe) e = toulmin_error_wrap(pe, "usage: %s.%s", section, kv);
            }
        }
        if (e) { toulmin__params_free(ps, n); return e; }
        ps[n].name = strdup(kv);
        ps[n].type = strdup(v->value);
        n++;
        if (!ps[n - 1].name || !ps[n - 1].type) { toulmin__params_free(ps, n); return toulmin_errorf("toulmin: out of memory"); }
        if (strcmp(kv, TOULMIN_WILDCARD_NAME) == 0) wild = true;
    }
    if (wild && n > 1) {
        toulmin__params_free(ps, n);
        return toulmin_errorf("usage: %s: \"%s\" (any input name) must be the only name", section, TOULMIN_WILDCARD_NAME);
    }
    *out = ps;
    *out_n = n;
    return NULL;
}

toulmin_error *toulmin_parse_usage(const char *s, toulmin_usage *out) {
    memset(out, 0, sizeof *out);
    yparser p = { 0 };
    if (!ysplit(&p, s ? s : "")) { free(p.lines); return p.err; }
    if (p.n == 0) { free(p.lines); return NULL; }
    ynode *root = yblock(&p);
    if (!p.err && p.idx < p.n) yfail(&p, p.lines[p.idx].lineno, "did not find expected <document start>");
    free(p.lines);
    if (p.err) { ynode_free(root); return p.err; }
    toulmin_error *err = NULL;
    if (root->kind != Y_MAP) err = toulmin_errorf("usage: top level must be a map with in/out");
    for (size_t i = 0; !err && i + 1 < root->n; i += 2) {
        const char *key = root->items[i]->kind == Y_SCALAR ? root->items[i]->value : "";
        bool is_in = strcmp(key, "in") == 0, is_out = strcmp(key, "out") == 0;
        if (!is_in && !is_out) { err = toulmin_errorf("usage: unknown key \"%s\" (want in or out)", key); break; }
        if ((is_in && out->has_in) || (is_out && out->has_out)) { err = toulmin_errorf("usage: duplicate \"%s\"", key); break; }
        if (is_in) { err = toulmin__parse_params("in", root->items[i + 1], &out->in, &out->n_in); out->has_in = !err; }
        else       { err = toulmin__parse_params("out", root->items[i + 1], &out->out, &out->n_out); out->has_out = !err; }
    }
    ynode_free(root);
    if (err) toulmin_usage_free(out);
    return err;
}

/* --- Go 형 식 인식(isTypeExpr(parser.ParseExpr(s))) --- */

typedef struct gtok { const char *s; size_t n; } gtok;
typedef struct gparser { const char *s; size_t i; gtok t; bool bad; } gparser;

static void gnext(gparser *g) {
    const char *s = g->s;
    while (s[g->i] == ' ' || s[g->i] == '\t' || s[g->i] == '\n' || s[g->i] == '\r') g->i++;
    size_t st = g->i;
    unsigned char c = (unsigned char)s[st];
    if (c == '\0') { g->t = (gtok){ s + st, 0 }; return; }
    if (isalpha(c) || c == '_' || c >= 0x80) {
        while (isalnum((unsigned char)s[g->i]) || s[g->i] == '_' || (unsigned char)s[g->i] >= 0x80) g->i++;
    } else if (isdigit(c)) {
        while (isalnum((unsigned char)s[g->i]) || s[g->i] == '_' || s[g->i] == '.') g->i++;
    } else if (c == '.' && s[st + 1] == '.' && s[st + 2] == '.') {
        g->i += 3;
    } else if (c == '<' && s[st + 1] == '-') {
        g->i += 2;
    } else if (strchr("*[](){},.;~|", (int)c)) {
        g->i++;
    } else {
        g->bad = true;   /* 형 식에 올 수 없는 연산자 등 */
        g->i++;
    }
    g->t = (gtok){ s + st, g->i - st };
}

static bool gis(const gparser *g, const char *lit) {
    return g->t.n == strlen(lit) && strncmp(g->t.s, lit, g->t.n) == 0;
}

static bool gis_ident(const gparser *g) {
    unsigned char c = g->t.n ? (unsigned char)g->t.s[0] : 0;
    return c && (isalpha(c) || c == '_' || c >= 0x80);
}

static bool gis_keyword(const gparser *g) {
    static const char *const kw[] = { "break", "case", "chan", "const", "continue", "default", "defer", "else",
        "fallthrough", "for", "func", "go", "goto", "if", "import", "interface", "map", "package", "range",
        "return", "select", "struct", "switch", "type", "var" };
    for (size_t i = 0; i < sizeof kw / sizeof kw[0]; i++) if (gis(g, kw[i])) return true;
    return false;
}

static bool gexpect(gparser *g, const char *lit) {
    if (!gis(g, lit)) return false;
    gnext(g);
    return true;
}

static bool gtype(gparser *g);

/* 짝 맞는 { … } 건너뛰기(interface·struct 본문) */
static bool gskip_braces(gparser *g) {
    if (!gexpect(g, "{")) return false;
    int depth = 1;
    while (depth > 0) {
        if (g->t.n == 0 || g->bad) return false;
        if (gis(g, "{")) depth++;
        else if (gis(g, "}")) depth--;
        gnext(g);
    }
    return true;
}

/* 매개변수 목록 ( … ) : [이름] [...]형 을 쉼표로 */
static bool gparams(gparser *g) {
    if (!gexpect(g, "(")) return false;
    while (!gis(g, ")")) {
        gexpect(g, "...");
        if (!gtype(g)) return false;
        if (!gis(g, ",") && !gis(g, ")")) {          /* 앞의 것은 이름이었다 */
            gexpect(g, "...");
            if (!gtype(g)) return false;
        }
        if (!gexpect(g, ",")) break;
    }
    return gexpect(g, ")");
}

static bool gsignature(gparser *g) {
    if (!gparams(g)) return false;
    if (gis(g, "(")) return gparams(g);
    if (g->t.n == 0 || gis(g, ",") || gis(g, ")") || gis(g, "]") || gis(g, "}") || gis(g, ";")) return true;
    return gtype(g);
}

/* 형 인자 / 배열 길이 자리의 원소: 형 또는 정수 상수 */
static bool gtype_or_const(gparser *g) {
    if (g->t.n && isdigit((unsigned char)g->t.s[0])) { gnext(g); return true; }
    return gtype(g);
}

static bool gtype(gparser *g) {
    if (g->bad) return false;
    if (gexpect(g, "*")) return gtype(g);
    if (gexpect(g, "(")) { if (!gtype(g)) return false; return gexpect(g, ")"); }
    if (gexpect(g, "[")) {
        if (gexpect(g, "]")) return gtype(g);
        if (!gexpect(g, "...") && !gtype_or_const(g)) return false;
        if (!gexpect(g, "]")) return false;
        return gtype(g);
    }
    if (gexpect(g, "map")) {
        if (!gexpect(g, "[") || !gtype(g) || !gexpect(g, "]")) return false;
        return gtype(g);
    }
    if (gexpect(g, "chan")) { gexpect(g, "<-"); return gtype(g); }
    if (gexpect(g, "<-")) { if (!gexpect(g, "chan")) return false; return gtype(g); }
    if (gexpect(g, "func")) return gsignature(g);
    if (gexpect(g, "interface") || gexpect(g, "struct")) return gskip_braces(g);
    if (!gis_ident(g) || gis_keyword(g)) return false;
    gnext(g);
    if (gexpect(g, ".")) {
        if (!gis_ident(g) || gis_keyword(g)) return false;
        gnext(g);
    }
    if (gexpect(g, "[")) {                           /* 형 인자 List[int], Pair[int, string] */
        do {
            if (gis(g, "]")) break;
            if (!gtype_or_const(g)) return false;
        } while (gexpect(g, ","));
        if (!gexpect(g, "]")) return false;
    }
    return !g->bad;
}

bool toulmin__is_type_expr(const char *s) {
    if (!s) return false;
    gparser g = { s, 0, { s, 0 }, false };
    gnext(&g);
    if (g.t.n == 0) return false;
    if (gis(&g, "(")) return false;                  /* ParenExpr는 형 식으로 치지 않는다 */
    if (!gtype(&g)) return false;
    return !g.bad && g.t.n == 0;
}
