#define _POSIX_C_SOURCE 200809L   /* strdup — 전 .c 공통 규약 */

#include "internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* err_msg에 메시지만 포맷 기록(builder_err 미변경). */
void toulmin__set_error(toulmin_graph *g, toulmin_status st, const char *fmt, ...) {
    (void)st;
    if (!g) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g->err_msg, sizeof g->err_msg, fmt, ap);
    va_end(ap);
}

/* 지연 빌더 오류: 세부 원인을 err_msg에 포맷하고, 첫 오류만 TOULMIN_ERR_BUILDER로 래치. */
void toulmin__builder_fail(toulmin_graph *g, toulmin_status st, const char *fmt, ...) {
    (void)st;
    if (!g) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g->err_msg, sizeof g->err_msg, fmt, ap);
    va_end(ap);
    if (g->builder_err == TOULMIN_OK) g->builder_err = TOULMIN_ERR_BUILDER;
}

/* rules 배열이 need개를 담도록 성장한다. */
bool toulmin__rules_reserve(toulmin_graph *g, size_t need) {
    if (need <= g->cap_rules) return true;
    size_t new_cap = g->cap_rules ? g->cap_rules * 2 : 8;
    while (new_cap < need) new_cap *= 2;
    toulmin_rule_meta *grown = realloc(g->rules, new_cap * sizeof *grown);
    if (!grown) { toulmin__set_error(g, TOULMIN_ERR_NOMEM, "out of memory"); return false; }
    g->rules = grown;
    g->cap_rules = new_cap;
    return true;
}

/* handles 배열에 핸들 포인터를 추가한다(graph가 소유). */
bool toulmin__handles_append(toulmin_graph *g, toulmin_rule *r) {
    if (g->n_handles == g->cap_handles) {
        size_t new_cap = g->cap_handles ? g->cap_handles * 2 : 8;
        toulmin_rule **grown = realloc(g->handles, new_cap * sizeof *grown);
        if (!grown) { toulmin__set_error(g, TOULMIN_ERR_NOMEM, "out of memory"); return false; }
        g->handles = grown;
        g->cap_handles = new_cap;
    }
    g->handles[g->n_handles++] = r;
    return true;
}

/* 규칙 메타의 specs 배열에 spec 포인터를 차용 추가한다. */
bool toulmin__specs_append(toulmin_graph *g, toulmin_rule_meta *m, toulmin_spec *spec) {
    if (m->n_specs == m->cap_specs) {
        size_t new_cap = m->cap_specs ? m->cap_specs * 2 : 4;
        toulmin_spec **grown = realloc(m->specs, new_cap * sizeof *grown);
        if (!grown) { toulmin__builder_fail(g, TOULMIN_ERR_NOMEM, "out of memory"); return false; }
        m->specs = grown;
        m->cap_specs = new_cap;
    }
    m->specs[m->n_specs++] = spec;
    return true;
}

/* supersedes 배열이 need개를 담도록 성장한다. */
bool toulmin__supersedes_reserve(toulmin_graph *g, size_t need) {
    if (need <= g->cap_supersedes) return true;
    size_t new_cap = g->cap_supersedes ? g->cap_supersedes * 2 : 8;
    while (new_cap < need) new_cap *= 2;
    toulmin_defeat_edge *grown = realloc(g->supersedes, new_cap * sizeof *grown);
    if (!grown) { toulmin__set_error(g, TOULMIN_ERR_NOMEM, "out of memory"); return false; }
    g->supersedes = grown;
    g->cap_supersedes = new_cap;
    return true;
}

/* defeats 배열이 need개를 담도록 성장한다. */
bool toulmin__defeats_reserve(toulmin_graph *g, size_t need) {
    if (need <= g->cap_defeats) return true;
    size_t new_cap = g->cap_defeats ? g->cap_defeats * 2 : 8;
    while (new_cap < need) new_cap *= 2;
    toulmin_defeat_edge *grown = realloc(g->defeats, new_cap * sizeof *grown);
    if (!grown) { toulmin__set_error(g, TOULMIN_ERR_NOMEM, "out of memory"); return false; }
    g->defeats = grown;
    g->cap_defeats = new_cap;
    return true;
}

toulmin_graph *toulmin_graph_create(const char *name) {
    toulmin_graph *g = calloc(1, sizeof *g);
    if (!g) return NULL;
    if (name) {
        g->name = strdup(name);
        if (!g->name) { free(g); return NULL; }
    }
    g->builder_err = TOULMIN_OK;
    return g;
}

void toulmin_graph_destroy(toulmin_graph *g) {
    if (!g) return;
    for (size_t i = 0; i < g->n_rules; i++) {
        free(g->rules[i].list);
        free(g->rules[i].item);
        free(g->rules[i].name);
        /* short_name은 name 내부를 가리키는 비소유 포인터 — free 금지 */
        free(g->rules[i].specs);   /* 배열만 — spec 자체는 호출자 소유 */
    }
    free(g->rules);
    for (size_t i = 0; i < g->n_handles; i++) free(g->handles[i]);
    free(g->handles);
    free(g->defeats);
    free(g->supersedes);
    for (size_t i = 0; i < g->n_funcs; i++) free(g->funcs[i].id);
    free(g->funcs);
    free(g->name);
    free(g);
}

const char *toulmin_graph_last_error(const toulmin_graph *g) {
    if (!g) return NULL;
    return g->err_msg;
}

void toulmin_graph_set_evidence_destructor(toulmin_graph *g, void (*dtor)(void *)) {
    if (!g) return;
    g->evidence_dtor = dtor;
}

/* 규칙 메타의 함수 포인터(bool 또는 verdict)를 정체성 키용 범용 포인터로. */
toulmin__any_fn toulmin__meta_fn(const toulmin_rule_meta *m) {
    return m->fn ? (toulmin__any_fn)m->fn : (toulmin__any_fn)m->vfn;
}

/* 규칙을 등록한다. fn(bool)과 vfn(verdict) 중 정확히 하나만 non-NULL로 넘긴다.
   실패(NULL 인자/중복/메모리) 시 NULL + last_error 기록. */
static toulmin_rule *toulmin__register(toulmin_graph *g, toulmin_rule_func fn, toulmin_verdict_func vfn,
                             void *user_data, toulmin_strength strength, const char *role) {
    if (!g) return NULL;
    if (!fn && !vfn) { toulmin__set_error(g, TOULMIN_ERR_INVALID_ARG, "fn must not be NULL"); return NULL; }

    toulmin__any_fn key = fn ? (toulmin__any_fn)fn : (toulmin__any_fn)vfn;
    char *rid = toulmin__rule_id(g, key, user_data, NULL, 0);
    if (!rid) { toulmin__set_error(g, TOULMIN_ERR_NOMEM, "out of memory"); return NULL; }

    /* 중복 검출: 같은 (fn, user_data) 쌍 → 같은 funcID → 이름 충돌 */
    for (size_t i = 0; i < g->n_rules; i++) {
        if (strcmp(g->rules[i].name, rid) == 0) {
            toulmin__set_error(g, TOULMIN_ERR_DUPLICATE, "duplicate rule registration: %s", rid);
            free(rid);
            return NULL;
        }
    }

    if (!toulmin__rules_reserve(g, g->n_rules + 1)) { free(rid); return NULL; }
    size_t idx = g->n_rules++;
    toulmin_rule_meta *m = &g->rules[idx];
    memset(m, 0, sizeof *m);
    m->name = rid;
    m->short_name = toulmin__short_name(rid);   /* name 내부 포인터(비소유) */
    m->qualifier = 1.0;
    m->strength = strength;
    m->role = role;                         /* 정적 문자열 */
    m->fn = fn;
    m->vfn = vfn;
    m->user_data = user_data;

    toulmin_rule *r = malloc(sizeof *r);
    if (!r) {
        toulmin__set_error(g, TOULMIN_ERR_NOMEM, "out of memory");
        g->n_rules--;         /* 방금 예약한 메타 롤백 */
        free(rid);
        return NULL;
    }
    r->graph = g;
    r->idx = idx;
    if (!toulmin__handles_append(g, r)) {   /* NOMEM → set_error 내부 기록 */
        free(r);
        g->n_rules--;
        free(rid);
        return NULL;
    }
    return r;
}

/* bool 규칙: true → +1, false → -1 (평가 시 변환). */
toulmin_rule *toulmin_graph_rule(toulmin_graph *g, toulmin_rule_func fn, void *user_data) {
    return toulmin__register(g, fn, NULL, user_data, TOULMIN_DEFEASIBLE, "rule");
}

toulmin_rule *toulmin_graph_counter(toulmin_graph *g, toulmin_rule_func fn, void *user_data) {
    return toulmin__register(g, fn, NULL, user_data, TOULMIN_DEFEASIBLE, "counter");
}

toulmin_rule *toulmin_graph_except(toulmin_graph *g, toulmin_rule_func fn, void *user_data) {
    return toulmin__register(g, fn, NULL, user_data, TOULMIN_DEFEATER, "except");
}

/* verdict 규칙: 규칙 함수가 v ∈ [-1,1]을 직접 낸다. */
toulmin_rule *toulmin_graph_rule_verdict(toulmin_graph *g, toulmin_verdict_func fn, void *user_data) {
    return toulmin__register(g, NULL, fn, user_data, TOULMIN_DEFEASIBLE, "rule");
}

toulmin_rule *toulmin_graph_counter_verdict(toulmin_graph *g, toulmin_verdict_func fn, void *user_data) {
    return toulmin__register(g, NULL, fn, user_data, TOULMIN_DEFEASIBLE, "counter");
}

toulmin_rule *toulmin_graph_except_verdict(toulmin_graph *g, toulmin_verdict_func fn, void *user_data) {
    return toulmin__register(g, NULL, fn, user_data, TOULMIN_DEFEATER, "except");
}
