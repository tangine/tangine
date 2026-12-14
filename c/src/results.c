#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include "internal.h"

#include <stdlib.h>

/* opaque toulmin_results 실체. */
struct toulmin_results {
    toulmin_results *groups, *next;
    bool owns_names;
    toulmin_eval_result *items;
    size_t          len, cap;
    /* dtor 등록 시 evidence를 이관받아 소유. trace 모드에선 워런트 패스마다
       추가되므로 append+grow 구조 + 포인터 중복 제거로 이중 해제를 막는다. */
    void          **owned_evidence;
    size_t          n_owned, cap_owned;
    void          (*evidence_dtor)(void *);
};

/* graph의 evidence_dtor를 연결한 빈 컨테이너를 만든다. */
toulmin_results *toulmin__results_create(toulmin_graph *g) {
    toulmin_results *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->evidence_dtor = g->evidence_dtor;
    return r;
}

/* 결과 항목 하나를 추가한다. 성장 실패 시 false. */
bool toulmin__results_append(toulmin_results *r, toulmin_eval_result item) {
    if (r->len == r->cap) {
        size_t new_cap = r->cap ? r->cap * 2 : 4;
        toulmin_eval_result *grown = realloc(r->items, new_cap * sizeof *grown);
        if (!grown) return false;
        r->items = grown;
        r->cap = new_cap;
    }
    r->items[r->len++] = item;
    return true;
}

/* 이미 소유한 포인터인지 검사(distinct pointer마다 1회 계약). */
static bool toulmin__owned_has(const toulmin_results *r, const void *ev) {
    for (size_t k = 0; k < r->n_owned; k++)
        if (r->owned_evidence[k] == ev) return true;
    return false;
}

static void adopt(toulmin_results *r, void *ev) {
    if (!r->evidence_dtor || !ev || toulmin__owned_has(r, ev)) return;
    if (r->n_owned == r->cap_owned) {
        size_t nc = r->cap_owned ? r->cap_owned * 2 : 8;
        void **grown = realloc(r->owned_evidence, nc * sizeof *grown);
        if (!grown) return;
        r->owned_evidence = grown;
        r->cap_owned = nc;
    }
    r->owned_evidence[r->n_owned++] = ev;
}

/* Quantified rows belong to the outer result. Pool user evidence across
   all rules and trace passes so repeated pointers are released once. */
void toulmin__results_adopt_evidence(toulmin_results *r, toulmin_eval_state *es) {
    if (!r) return;
    for (size_t i = 0; i < es->g->n_rules; i++) {
        void *ev = es->evidence[i];
        if (!ev) continue;
        if (!es->g->rules[i].list) {
            adopt(r, ev);
            continue;
        }
        toulmin_results *rows = ev;
        rows->next = r->groups;
        rows->owns_names = true;
        r->groups = rows;
        for (size_t j = 0; j < rows->len; j++) adopt(r, rows->items[j].evidence);
    }
}

void toulmin__results_abandon(toulmin_results *r, toulmin_eval_state *es) {
    toulmin__results_adopt_evidence(r, es);
    toulmin_results_destroy(r);
}

const toulmin_eval_result *toulmin_results_items(const toulmin_results *r, size_t *out_len) {
    if (out_len) *out_len = r ? r->len : 0;
    return r ? r->items : NULL;
}

void toulmin_results_destroy(toulmin_results *r) {
    if (!r) return;
    if (r->evidence_dtor)
        for (size_t i = 0; i < r->n_owned; i++)
            if (r->owned_evidence[i]) r->evidence_dtor(r->owned_evidence[i]);
    while (r->groups) {
        toulmin_results *rows = r->groups;
        r->groups = rows->next;
        toulmin_results_destroy(rows);
    }
    if (r->owns_names)
        for (size_t i = 0; i < r->len; i++) free((void *)r->items[i].name);
    free(r->owned_evidence);
    for (size_t i = 0; i < r->len; i++) free(r->items[i].trace);   /* Phase 004 */
    free(r->items);
    free(r);
}
