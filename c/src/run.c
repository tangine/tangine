#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include "internal.h"

#include <stdlib.h>

/* 실행 합성 재귀 깊이 백스톱 — 정적 순환 감지가 못 보는 폭주 합성 대비(런타임 방어). */
enum { TOULMIN_RUN_MAX_DEPTH = 64 };

const toulmin_results *toulmin_run_result_results(const toulmin_run_result *rr) {
    return rr ? rr->results : NULL;
}

const toulmin_trace *toulmin_run_result_trace(const toulmin_run_result *rr) {
    return rr ? rr->trace : NULL;
}

/* trace(nodes 배열)와 results(evidence 풀)를 함께 해제한다 — evidence는 여기서 정확히 1회.
   trace 엔트리는 같은 evidence 포인터를 차용만 하므로 이중 해제가 없다. */
void toulmin_run_result_destroy(toulmin_run_result *rr) {
    if (!rr) return;
    toulmin__trace_destroy_internal(rr->trace);   /* nodes 배열만 free — 차용 항목은 유지 */
    toulmin_results_destroy(rr->results);         /* evidence dtor 1회 호출 지점 */
    free(rr);
}

/* full pass 평가 → 전 노드 평면 trace(등록 순서 조립, 인덱스 i ↔ g->rules[i]) → Active
   노드만 (a) 핸들러 → (b) 하위 그래프 Run 순으로 디스패치. ctx는 아래로 흐르고(공유 가변),
   각 레벨은 자기 trace를 만든다. 하위 verdict는 격리되고 오류만 위로 전파된다. */
static toulmin_status toulmin__run_depth(toulmin_graph *g, toulmin_context *ctx, toulmin_eval_option o,
                               int depth, toulmin_run_result **out) {
    if (depth > TOULMIN_RUN_MAX_DEPTH) {
        toulmin__set_error(g, TOULMIN_ERR_RUN_DEPTH,
                      "run depth exceeded %d (possible runaway composition)",
                      TOULMIN_RUN_MAX_DEPTH);
        return TOULMIN_ERR_RUN_DEPTH;
    }

    toulmin_eval_state es;
    toulmin_results *results = NULL;
    toulmin_status st = toulmin__evaluate_internal(g, ctx, o, /*full=*/true, &results, &es);
    if (st != TOULMIN_OK) return st;   /* 실패 시 es/results는 내부에서 이미 정리됨 */

    /* 전 노드 평면 trace — 등록 순서. inactive 노드는 verdict 0.0(캐시 미존재). */
    toulmin_trace *tr = toulmin__trace_create(g->n_rules, ctx);
    if (!tr) {
        toulmin__results_adopt_evidence(results, &es);   /* evidence 회수 후 폐기 */
        toulmin__eval_state_free(&es);
        toulmin_results_destroy(results);
        return TOULMIN_ERR_NOMEM;
    }
    for (size_t i = 0; i < g->n_rules; i++) {
        toulmin_rule_meta *m = &g->rules[i];
        tr->nodes[i] = (toulmin_trace_entry){
            .name        = m->short_name,   /* = Claim */
            .role        = m->role,         /* Run trace는 등록 role 사용 */
            .activated   = es.active[i],
            .qualifier   = m->qualifier,
            .verdict     = es.has_verdict[i] ? es.verdict[i] : 0.0,
            .evidence    = es.evidence[i],
            .ground      = ctx,             /* = Ground: ctx 그대로, 전 entry 동일 */
            .specs       = m->specs,        /* = Backing */
            .n_specs     = m->n_specs,
            .duration_ms = 0.0,             /* full pass는 non-trace — 측정 없음 */
            .rule_verdict = es.ran[i] ? es.rule_verdict[i] : -1.0,   /* 규칙 자신의 v */
            .excluded    = es.excluded ? es.excluded[i] : false,   /* supersede 배제 */
        };
    }

    toulmin__results_adopt_evidence(results, &es);   /* evidence 풀 이관(노드당 1회) */
    toulmin__eval_state_free(&es);

    toulmin_run_result *rr = malloc(sizeof *rr);
    if (!rr) {
        toulmin__trace_destroy_internal(tr);
        toulmin_results_destroy(results);
        return TOULMIN_ERR_NOMEM;
    }
    rr->results = results;
    rr->trace = tr;
    *out = rr;   /* 이후 오류여도 rr은 유효 — 호출자 destroy */

    /* 디스패치: Active(activated(규칙 v > -1) && verdict > 0)만, 등록 순서(결정적). */
    for (size_t i = 0; i < g->n_rules; i++) {
        toulmin_rule_meta *m = &g->rules[i];
        const toulmin_trace_entry *self = &tr->nodes[i];
        if (!(self->activated && self->verdict > 0.0)) continue;

        if (m->run_on) {   /* (a) 핸들러 먼저 */
            toulmin_status hst = m->run_on(self, tr, m->run_on_data);
            if (hst != TOULMIN_OK) {
                toulmin__set_error(g, TOULMIN_ERR_HANDLER,
                              "run_on \"%s\": handler failed (status %d)",
                              self->name, hst);
                return TOULMIN_ERR_HANDLER;   /* *out 유지 — trace 검시 가능 */
            }
        }
        if (m->run_graph) {   /* (b) 실행 간선 — 하위 그래프 Run */
            toulmin_run_result *sub_rr = NULL;
            toulmin_status sst = toulmin__run_depth(m->run_graph, ctx, o, depth + 1, &sub_rr);
            toulmin_run_result_destroy(sub_rr);   /* verdict 격리 — 하위 결과는 위로 안 샘 */
            if (sst != TOULMIN_OK) {
                toulmin__set_error(g, sst, "run \"%s\" -> \"%s\": %s",
                              self->name, m->run_graph->name,
                              toulmin_graph_last_error(m->run_graph));
                return sst;
            }
        }
    }
    return TOULMIN_OK;
}

toulmin_status toulmin_graph_run(toulmin_graph *g, toulmin_context *ctx,
                       const toulmin_eval_option *opt, toulmin_run_result **out) {
    if (out) *out = NULL;
    if (!g || !ctx || !out) return TOULMIN_ERR_INVALID_ARG;
    if (g->builder_err != TOULMIN_OK) return g->builder_err;   /* 순환 검사 전 fast-fail */

    /* 실행 합성 순환 — 최상위 1회. */
    const toulmin_graph *cyc = NULL;
    toulmin__gcolor_set set = {0};
    toulmin_status st = toulmin__run_cycle_dfs(g, &set, &cyc);
    toulmin_eval_option o = toulmin__resolve_option(opt);
    /* The root is prepared by run_depth before any callback. Check every
       reachable child, even under rules that may turn out to be inactive. */
    for (size_t i=1; st==TOULMIN_OK && i<set.len; i++) {
        toulmin_graph *sub=set.items[i].g;
        toulmin_eval_state es;
        size_t claim;
        st=toulmin__prepare(sub,ctx,o,&es,&claim);
        if (st==TOULMIN_OK) toulmin__eval_state_free(&es);
        else {
            const char *why=toulmin_graph_last_error(sub);
            toulmin__set_error(g,st,"subgraph %s: %s",sub->name?sub->name:"",why?why:"invalid graph");
        }
    }
    toulmin__gcolor_set_free(&set);
    if (st == TOULMIN_ERR_RUN_CYCLE) {
        toulmin__set_error(g, st, "run cycle detected at graph \"%s\"",
                      cyc && cyc->name ? cyc->name : "");
        return st;
    }
    if (st != TOULMIN_OK) return st;


    o.trace = false;      /* 강제 off — full pass는 공유·비초기화 상태에서만 정확 */
    o.duration = false;
    return toulmin__run_depth(g, ctx, o, 0, out);
}
