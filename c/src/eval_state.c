#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

/* tangine_eval_state의 모든 배열을 해제한다(evidence 자체는 소유권 규약상 손대지 않음). */
void tangine__eval_state_free(tangine_eval_state *es) {
    if (!es) return;
    if (es->attackers && es->g) {
        for (size_t i = 0; i < es->g->n_rules; i++) free(es->attackers[i]);
    }
    if (es->incoming && es->g) {
        for (size_t i = 0; i < es->g->n_rules; i++) free(es->incoming[i]);
    }
    free(es->attackers);
    free(es->incoming);
    free(es->has_support);
    free(es->n_attackers);
    free(es->is_attacker);
    free(es->cycles);
    free(es->ran);
    free(es->active);
    free(es->has_verdict);
    free(es->verdict);
    free(es->rule_verdict);
    free(es->applicability);
    free(es->evidence);
    free(es->excluded);
    free(es->trace);
    memset(es, 0, sizeof *es);
}

/* 인덱스 배열과 attacker 인접 리스트를 구성한다.
   0 초기화가 곧 기본값(ran=false, verdict 캐시 없음). */
tangine_status tangine__eval_state_init(tangine_eval_state *es, tangine_graph *g, tangine_context *ctx) {
    memset(es, 0, sizeof *es);
    es->g = g;
    es->ctx = ctx;
    es->err = TANGINE_OK;

    size_t n = g->n_rules;
    if (n == 0) return TANGINE_OK;   /* 노드 없음 — 배열은 NULL 유지 */

    es->attackers   = calloc(n, sizeof *es->attackers);
    es->has_support = calloc(n, sizeof *es->has_support);
    es->incoming    = calloc(n, sizeof *es->incoming);
    es->n_attackers = calloc(n, sizeof *es->n_attackers);
    es->is_attacker = calloc(n, sizeof *es->is_attacker);
    es->ran         = calloc(n, sizeof *es->ran);
    es->active      = calloc(n, sizeof *es->active);
    es->has_verdict = calloc(n, sizeof *es->has_verdict);
    es->verdict     = calloc(n, sizeof *es->verdict);
    es->rule_verdict  = calloc(n, sizeof *es->rule_verdict);
    es->applicability = calloc(n, sizeof *es->applicability);
    es->evidence    = calloc(n, sizeof *es->evidence);
    es->excluded    = calloc(n, sizeof *es->excluded);
    if (!es->attackers || !es->incoming || !es->has_support || !es->n_attackers || !es->is_attacker ||
        !es->ran || !es->active || !es->has_verdict || !es->verdict ||
        !es->rule_verdict || !es->applicability || !es->evidence || !es->excluded) {
        tangine__eval_state_free(es);
        return TANGINE_ERR_NOMEM;
    }

    /* 1) 노드별 attacker 수 집계 */
    for (size_t e = 0; e < g->n_defeats; e++)
        es->n_attackers[g->defeats[e].to_idx]++;

    /* 2) 리스트 할당 후 n_attackers를 채움 카운터로 재사용 */
    for (size_t i = 0; i < n; i++) {
        if (es->n_attackers[i]) {
            es->attackers[i] = malloc(es->n_attackers[i] * sizeof **es->attackers);
            es->incoming[i]    = malloc(es->n_attackers[i] * sizeof **es->incoming);
            if (!es->attackers[i] || !es->incoming[i]) {
                tangine__eval_state_free(es);
                return TANGINE_ERR_NOMEM;
            }
        }
        es->n_attackers[i] = 0;
    }

    /* 3) 간선(+강도) 채우기 + attacker set 표시 */
    for (size_t e = 0; e < g->n_defeats; e++) {
        size_t from = g->defeats[e].from_idx;
        size_t to   = g->defeats[e].to_idx;
        es->incoming[to][es->n_attackers[to]] = &g->defeats[e];
        if (g->defeats[e].support && g->defeats[e].force > 0) es->has_support[to] = true;
        es->attackers[to][es->n_attackers[to]++] = from;
        es->is_attacker[from] = true;
    }

    return TANGINE_OK;
}
