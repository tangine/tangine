#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include "internal.h"

#include <stdlib.h>

/* opaque tangine_results 실체. */
struct tangine_results {
    tangine_eval_result claim; /* first member, address shared with the owner */
    tangine_results *groups, *next;
    bool owns_names;
    tangine_eval_result *items;
    size_t          len, cap;
    /* dtor 등록 시 evidence를 이관받아 소유. trace 모드에선 워런트 패스마다
       추가되므로 append+grow 구조 + 포인터 중복 제거로 이중 해제를 막는다. */
    void          **owned_evidence;
    size_t          n_owned, cap_owned;
    void          (*evidence_dtor)(void *);
};

/* graph의 evidence_dtor를 연결한 빈 컨테이너를 만든다. */
tangine_results *tangine__results_create(tangine_graph *g) {
    tangine_results *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->evidence_dtor = g->evidence_dtor;
    return r;
}

/* 결과 항목 하나를 추가한다. 성장 실패 시 false. */
bool tangine__results_append(tangine_results *r, tangine_eval_result item) {
    if (r->len == r->cap) {
        size_t new_cap = r->cap ? r->cap * 2 : 4;
        tangine_eval_result *grown = realloc(r->items, new_cap * sizeof *grown);
        if (!grown) return false;
        r->items = grown;
        r->cap = new_cap;
    }
    r->items[r->len++] = item;
    return true;
}

/* 이미 소유한 포인터인지 검사(distinct pointer마다 1회 계약). */
static bool tangine__owned_has(const tangine_results *r, const void *ev) {
    for (size_t k = 0; k < r->n_owned; k++)
        if (r->owned_evidence[k] == ev) return true;
    return false;
}

static void adopt(tangine_results *r, void *ev) {
    if (!r->evidence_dtor || !ev || tangine__owned_has(r, ev)) return;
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
void tangine__results_adopt_evidence(tangine_results *r, tangine_eval_state *es) {
    if (!r) return;
    for (size_t i = 0; i < es->g->n_rules; i++) {
        void *ev = es->evidence[i];
        if (!ev) continue;
        if (!es->g->rules[i].list) {
            adopt(r, ev);
            continue;
        }
        tangine_results *rows = ev;
        rows->next = r->groups;
        rows->owns_names = true;
        r->groups = rows;
        for (size_t j = 0; j < rows->len; j++) adopt(r, rows->items[j].evidence);
    }
}

void tangine__results_abandon(tangine_results *r, tangine_eval_state *es) {
    tangine__results_adopt_evidence(r, es);
    tangine_results_destroy(r);
}

const tangine_eval_result *tangine_results_items(const tangine_results *r, size_t *out_len) {
    if (out_len) *out_len = r ? r->len : 0;
    return r ? r->items : NULL;
}

void tangine_results_destroy(tangine_results *r) {
    if (!r) return;
    if (r->evidence_dtor)
        for (size_t i = 0; i < r->n_owned; i++)
            if (r->owned_evidence[i]) r->evidence_dtor(r->owned_evidence[i]);
    while (r->groups) {
        tangine_results *rows = r->groups;
        r->groups = rows->next;
        tangine_results_destroy(rows);
    }
    if (r->owns_names)
        for (size_t i = 0; i < r->len; i++) free((void *)r->items[i].name);
    free(r->owned_evidence);
    for (size_t i = 0; i < r->len; i++) free(r->items[i].trace);   /* Phase 004 */
    free(r->items);
    free(r);
}

/* Only snapshot values whose ownership is known. A raw evidence pointer can
   refer to arbitrary host storage and cannot safely outlive the evaluation. */
static tangine_value *snapshot_rows(const tangine_results *r);

static tangine_value *snapshot_evidence(const tangine_results *r, void *ev) {
    for (const tangine_results *group = r->groups; group; group = group->next)
        if (ev == group) return snapshot_rows(group);
    if (!ev || r->evidence_dtor != tangine_value_release) return tangine_value_nil();
    return tangine_value_retain(ev);
}

static bool put(tangine_value *map, const char *key, tangine_value *value) {
    return value && tangine_value_map_set(map, key, value) == TANGINE_OK;
}

static tangine_value *snapshot_trace(const tangine_results *r, const tangine_eval_result *row) {
    tangine_value *trace = tangine_value_list();
    if (!trace) return NULL;
    for (size_t i = 0; i < row->n_trace; i++) {
        const tangine_trace_entry *t = row->trace + i;
        tangine_value *node = tangine_value_map();
        if (!node || !put(node, "name", tangine_value_string(t->name)) ||
            !put(node, "role", tangine_value_string(t->role)) ||
            !put(node, "activated", tangine_value_bool(t->activated)) ||
            !put(node, "excluded", tangine_value_bool(t->excluded)) ||
            !put(node, "qualifier", tangine_value_float(t->qualifier)) ||
            !put(node, "verdict", tangine_value_float(t->verdict)) ||
            !put(node, "rule_verdict", tangine_value_float(t->rule_verdict)) ||
            !put(node, "duration_ms", tangine_value_float(t->duration_ms)) ||
            !put(node, "evidence", snapshot_evidence(r, t->evidence))) {
            tangine_value_release(node);
            tangine_value_release(trace);
            return NULL;
        }
        if (tangine_value_list_append(trace, node)) {
            tangine_value_release(trace);
            return NULL;
        }
    }
    return trace;
}

static tangine_value *snapshot_rows(const tangine_results *r) {
    tangine_value *list = tangine_value_list();
    if (!list) return NULL;
    for (size_t i = 0; i < r->len; i++) {
        const tangine_eval_result *row = r->items + i;
        tangine_value *item = tangine_value_map();
        if (!item || !put(item, "name", tangine_value_string(row->name)) ||
            !put(item, "verdict", tangine_value_float(row->verdict)) ||
            !put(item, "applicability", tangine_value_float(row->applicability)) ||
            !put(item, "evidence", snapshot_evidence(r, row->evidence)) ||
            (row->n_trace && !put(item, "trace", snapshot_trace(r, row)))) {
            tangine_value_release(item);
            tangine_value_release(list);
            return NULL;
        }
        if (tangine_value_list_append(list, item)) {
            tangine_value_release(list);
            return NULL;
        }
    }
    return list;
}

/* Publish only after the full record exists. Copy the outer map because
   quantified calls and endpoint loops may see a parent map through get. */
tangine_status tangine__record_judgment(tangine_context *ctx, const char *name, const tangine_results *r) {
    if (!name || !*name || !ctx->get || !ctx->set) return TANGINE_OK;
    double verdict = r->len ? r->items->verdict : -1;
    tangine_value *record = tangine_value_map();
    if (!record || !put(record, "verdict", tangine_value_float(verdict)) ||
        !put(record, "results", snapshot_rows(r))) {
        tangine_value_release(record);
        return TANGINE_ERR_NOMEM;
    }
    const tangine_value *old = ctx->get(ctx, "judgments");
    tangine_value *map = tangine_value_kind_of(old) == TANGINE_VALUE_MAP ?
                         tangine__value_map_copy(old) : tangine_value_map();
    if (!map) { tangine_value_release(record); return TANGINE_ERR_NOMEM; }
    if (!put(map, name, record)) { tangine_value_release(map); return TANGINE_ERR_NOMEM; }
    tangine__store_judgments(ctx, map);
    return TANGINE_OK;
}

tangine_eval_result *tangine__detach_claim(tangine_results *r) {
    r->claim=*r->items;
    free(r->items);
    r->items=NULL;
    r->len=r->cap=0;
    return &r->claim;
}

void tangine_eval_result_destroy(tangine_eval_result *claim) {
    if (!claim) return;
    free(claim->trace);
    tangine_results_destroy((tangine_results *)claim);
}
