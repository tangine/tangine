#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include "internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* n바이트 딥카피. n==0이면 NULL. 실패 시 NULL. */
static void *tangine__memdup(const void *src, size_t n) {
    if (n == 0) return NULL;
    void *dst = malloc(n);
    if (!dst) return NULL;
    memcpy(dst, src, n);
    return dst;
}

/* opt가 NULL이면 기본값. duration은 trace를 함의(Go/TS/Py와 동일). */
tangine_eval_option tangine__resolve_option(const tangine_eval_option *opt) {
    tangine_eval_option o = {0};
    if (opt) o = *opt;
    if (!o.alpha) o.alpha = 1;
    if (!o.n) o.n = 1;
    if (o.duration) o.trace = true;
    return o;
}

/* Evaluate trace의 role은 등록 role이 아니라 defeats 구조로 판정한다
   (Go inferRole / Py infer_role 동형). 등록 role은 Run trace(Phase 005)에서 사용. */
static const char *tangine__infer_role(const tangine_eval_state *es, size_t i) {
    if (es->g->rules[i].strength == TANGINE_DEFEATER) return "except";
    if (es->is_attacker[i]) return "counter";
    return "rule";
}

/* trace 버퍼에 엔트리를 추가한다. 성장 실패 시 false. */
static bool tangine__trace_append(tangine_eval_state *es, tangine_trace_entry e) {
    if (es->n_trace == es->cap_trace) {
        size_t nc = es->cap_trace ? es->cap_trace * 2 : 4;
        tangine_trace_entry *grown = realloc(es->trace, nc * sizeof *grown);
        if (!grown) return false;
        es->trace = grown;
        es->cap_trace = nc;
    }
    es->trace[es->n_trace++] = e;
    return true;
}

static tangine_status invoke(tangine_rule_meta *m, tangine_context *ctx, double *v, void **ev) {
    if (m->vfn) return m->vfn(ctx, m->specs, m->n_specs, m->user_data, v, ev);
    bool active = false;
    tangine_status st = m->fn(ctx, m->specs, m->n_specs, m->user_data, &active, ev);
    *v = active ? 1 : -1;
    return st;
}

static tangine_status quantify(tangine_eval_state *es, size_t i, double *v, void **ev) {
    tangine_rule_meta *m = &es->g->rules[i];
    const tangine_value *xs = es->ctx->get(es->ctx, m->list);
    if (tangine_value_kind_of(xs) != TANGINE_VALUE_LIST) {
        tangine__set_error(es->g, TANGINE_ERR_RULE, "%s: expected list", m->list);
        return es->err = TANGINE_ERR_RULE;
    }
    tangine_results *rows = tangine__results_create(es->g);
    if (!rows) return es->err = TANGINE_ERR_NOMEM;
    *ev = es->evidence[i] = rows;
    *v = m->any ? -1 : 1;
    for (size_t j = 0; j < tangine_value_len(xs); j++) {
        size_t cap = strlen(m->list) + 24;
        char *name = malloc(cap);
        tangine_context *ctx = tangine__child(es->ctx);
        if (!name || !ctx) {
            free(name);
            tangine_map_context_destroy(ctx);
            return es->err = TANGINE_ERR_NOMEM;
        }
        snprintf(name, cap, "%s[%zu]", m->list, j);
        ctx->set(ctx, m->item, tangine_value_list_at(xs, j));
        tangine_eval_result row = {.name = name, .verdict = -1};
        tangine_status st = invoke(m, ctx, &row.verdict, &row.evidence);
        tangine_map_context_destroy(ctx);
        row.applicability = (row.verdict + 1) / 2;
        if (!tangine__results_append(rows, row)) {
            free(name);
            return es->err = TANGINE_ERR_NOMEM;
        }
        if (st || !isfinite(row.verdict) || fabs(row.verdict) > 1) {
            tangine__set_error(es->g, TANGINE_ERR_RULE, "%s: failed (status %d, verdict %g)", name, st, row.verdict);
            return es->err = TANGINE_ERR_RULE;
        }
        *v = m->any ? fmax(*v, row.verdict) : fmin(*v, row.verdict);
    }
    return TANGINE_OK;
}

/* 규칙 함수를 원래 타입으로 호출해 자기 verdict v ∈ [-1,1]과 evidence를 얻는다.
   bool 규칙은 true → +1, false → -1로 바꾼다(Go boolRuleFunc 대응).
   실패 반환 또는 범위 밖·NaN verdict면 es->err를 TANGINE_ERR_RULE로 래치한다(Go safeCall 대응).
   범위 오류일 때 함수가 낸 evidence는 es->evidence[i]에 남겨 정리 경로
   (tangine__results_abandon)가 dtor로 회수하게 한다. */
static tangine_status tangine__call_rule(tangine_eval_state *es, size_t i, double *out_v, void **out_ev) {
    tangine_rule_meta *m = &es->g->rules[i];
    void *ev = NULL;
    double v = -1.0;
    tangine_status st;
    if (m->list) return quantify(es, i, out_v, out_ev);
    st = invoke(m, es->ctx, &v, &ev);
    if (st != TANGINE_OK) {
        tangine__set_error(es->g, TANGINE_ERR_RULE,
                      "rule \"%s\": failed (status %d)", m->name, st);
        es->err = TANGINE_ERR_RULE;
        return TANGINE_ERR_RULE;
    }
    if (isnan(v) || v < -1.0 || v > 1.0) {
        es->evidence[i] = ev;
        tangine__set_error(es->g, TANGINE_ERR_RULE,
                      "rule \"%s\": rule verdict %g out of range [-1, 1]", m->name, v);
        es->err = TANGINE_ERR_RULE;
        return TANGINE_ERR_RULE;
    }
    *out_v = v;
    *out_ev = ev;
    return TANGINE_OK;
}

/* 공격자가 예외(Except, defeater)로 게이트하는지: strength 또는 등록 role로 판정
   (Go isExceptAttacker 대응). 나머지 공격자는 분모에 들어가는 반박이다. */
static bool tangine__is_except_attacker(const tangine_eval_state *es, size_t j) {
    const tangine_rule_meta *m = &es->g->rules[j];
    return m->strength == TANGINE_DEFEATER || (m->role && strcmp(m->role, "except") == 0);
}

static double tangine__settle(tangine_eval_state *es, size_t i, double a_eff, double v, double gate) {
    es->applicability[i] = a_eff;
    double q = es->g->rules[i].qualifier * gate;
    if (q != 1) v = q * (1 + v) - 1;
    v = fmax(-1, fmin(1, v));
    es->has_verdict[i] = true;
    es->verdict[i] = v;
    return v;
}

/* Tarjan traversal over target -> attacker adjacency. Members form a linked
   list starting at root, with n_rules as the end marker. */
struct cycle_node {
    size_t index, low, root, next;
    bool stacked, cyclic, internal;
    double prev;
};

static void visit(tangine_eval_state *es, size_t v, size_t *tick, size_t *top) {
    struct cycle_node *c = es->cycles;
    c[v].index = c[v].low = ++*tick;
    c[v].next = *top;
    *top = v;
    c[v].stacked = true;
    bool self = false;
    for (size_t k = 0; k < es->n_attackers[v]; k++) {
        size_t w = es->attackers[v][k];
        if (w == v) self = true;
        if (!c[w].index) {
            visit(es, w, tick, top);
            if (c[w].low < c[v].low) c[v].low = c[w].low;
        } else if (c[w].stacked && c[w].index < c[v].low) {
            c[v].low = c[w].index;
        }
    }
    if (c[v].index != c[v].low) return;
    bool cyclic = self || *top != v;
    size_t head = es->g->n_rules;
    do {
        size_t w = *top;
        *top = c[w].next;
        c[w].next = head;
        c[w].stacked = false;
        c[w].root = v;
        c[w].cyclic = cyclic;
        head = w;
    } while (head != v);
}

static tangine_status index_cycles(tangine_eval_state *es, size_t *at) {
    size_t n = es->g->n_rules, tick = 0, top = n;
    struct cycle_node *c = es->cycles = calloc(n, sizeof *c);
    if (!c) return TANGINE_ERR_NOMEM;
    for (size_t i = 0; i < n; i++)
        if (!c[i].index) visit(es, i, &tick, &top);
    for (size_t i = 0; i < n; i++) {
        if (c[i].cyclic && tangine__is_except_attacker(es, i)) {
            *at = i;
            return TANGINE_ERR_CYCLE;
        }
        for (size_t k = 0; k < es->n_attackers[i]; k++) {
            size_t j = es->attackers[i][k];
            if (c[i].root != c[j].root) c[c[j].root].internal = true;
        }
    }
    for (size_t i = 0; i < n; i++)
        if (c[i].cyclic && !c[c[i].root].internal) {
            *at = i;
            return TANGINE_ERR_CYCLE;
        }
    return TANGINE_OK;
}

static double bind_rule(tangine_eval_state *es, size_t i, bool trace, bool with_duration) {
    tangine_rule_meta *m = &es->g->rules[i];

    if (!es->ran[i]) {
        es->ran[i] = true;
        double start = (trace && with_duration) ? tangine__now_ms() : 0.0;
        double rv = -1.0;
        void *ev = NULL;
        if (tangine__call_rule(es, i, &rv, &ev) != TANGINE_OK) return -1.0;
        es->rule_verdict[i] = rv;
        es->active[i]       = rv > -1.0;
        es->evidence[i]     = ev;

        if (trace) {
            double elapsed = with_duration ? tangine__now_ms() - start : 0.0;
            tangine_trace_entry entry = {
                .name         = m->short_name,          /* graph 소유 문자열 차용 */
                .role         = es->cycles && m->role ? m->role : tangine__infer_role(es, i),
                .activated    = es->active[i],
                .qualifier    = m->qualifier,
                .verdict      = 0.0,                     /* 기록 시점엔 미확정 */
                .evidence     = ev,
                .ground       = NULL,                    /* Evaluate 경로에선 미기록 */
                .specs        = m->specs,               /* = Backing, 차용 */
                .n_specs      = m->n_specs,
                .duration_ms  = elapsed,
                .rule_verdict = rv,                      /* 규칙 자신의 v */
                .excluded     = false,                   /* 워런트 평가 후 배제 패스가 표시 */
            };
            if (!tangine__trace_append(es, entry)) {
                tangine__set_error(es->g, TANGINE_ERR_NOMEM, "trace: out of memory");
                es->err = TANGINE_ERR_NOMEM;
                return -1.0;
            }
        }
    }

    return es->rule_verdict[i];
}

static double tangine__calc_node(tangine_eval_state *, size_t, bool, bool);

static double combine(tangine_eval_state *es, size_t i, bool trace, bool with_duration, double *rate) {
    tangine_rule_meta *m = &es->g->rules[i];
    *rate = es->alpha;
    if (!es->active[i] && (!es->has_support[i] || m->strength == TANGINE_STRICT)) return -1.0;

    double a = (es->rule_verdict[i] + 1.0) / 2.0;
    if (m->strength == TANGINE_STRICT) return tangine__settle(es, i, a, es->rule_verdict[i], 1);

    double support = 0, attack = 0, gate = 1.0;
    for (size_t k = 0; k < es->n_attackers[i]; k++) {
        size_t j = es->attackers[i][k];
        double vj = es->cycles && es->cycles[i].cyclic && es->cycles[i].root == es->cycles[j].root
                    ? es->cycles[j].prev : tangine__calc_node(es, j, trace, with_duration);
        if (es->err != TANGINE_OK) return -1.0;
        const tangine_defeat_edge *edge = es->incoming[i][k];
        double score = fmax(0, vj);
        if (!edge->support && tangine__is_except_attacker(es, j)) {
            gate *= 1 - edge->force * score;
            continue;
        }
        double weight = edge->force * (es->exponent == 1 ? score : pow(score, es->exponent));
        if (edge->support) support += weight;
        else attack += weight;
    }
    if (es->rule_verdict[i] == -1) es->active[i] = support > 0;
    double total = es->alpha + support;
    *rate = total + attack;
    double v = (es->alpha / *rate) * es->rule_verdict[i] + (support - attack) / *rate;
    return tangine__settle(es, i, ((es->alpha / total) * a + support / total) * gate, v, gate);
}

/* Read only previous-round values inside the component. External inputs
   come from the normal lazy cache. Never re-run callbacks during iteration. */
static double solve(tangine_eval_state *es, size_t id, bool trace, bool duration) {
    struct cycle_node *c = es->cycles;
    size_t root = c[id].root, n = es->g->n_rules;
    for (size_t v = root; v < n; v = c[v].next) {
        bind_rule(es, v, trace, duration);
        if (es->err) return -1;
        c[v].prev = es->rule_verdict[v];
    }
    for (size_t round = 0; round < 4096; round++) {
        double delta = 0;
        for (size_t v = root; v < n; v = c[v].next) {
            double rate;
            double value = combine(es, v, trace, duration, &rate);
            if (es->err) return -1;
            es->verdict[v] = c[v].prev - expm1(-rate) * (value - c[v].prev);
            es->has_verdict[v] = true;
            delta = fmax(delta, fabs(value - c[v].prev));
        }
        if (delta <= 1e-12) return es->verdict[id];
        for (size_t v = root; v < n; v = c[v].next) c[v].prev = es->verdict[v];
    }
    es->err = TANGINE_ERR_CYCLE;
    tangine__set_error(es->g, es->err, "rebuttal cycle at %s did not converge in 4096 rounds",
                        es->g->rules[id].name);
    return -1;
}

static double tangine__calc_node(tangine_eval_state *es, size_t i, bool trace, bool duration) {
    if (es->err) return -1;
    if (es->has_verdict[i]) return es->verdict[i];
    if (es->cycles && es->cycles[i].cyclic) return solve(es, i, trace, duration);
    bind_rule(es, i, trace, duration);
    if (es->err) return -1;
    double rate;
    return combine(es, i, trace, duration, &rate);
}

/* 보고 전용 배제 패스: 배제자 중 하나라도 a_eff > 0이면 target을 es->excluded에 표시한다.
   a_eff는 예외 게이트를 반영하고 반박은 반영하지 않는다(Strict는 a_eff = a). 비활성 배제자는
   settle에 이르지 않아 a_eff 0이다. 배제자는 모두 평가(멱등)하고 단락하지 않는다. 배제된
   배제자도 배제권을 유지한다. 평가 중 오류는 es->err에 래치된다. */
static void tangine__resolve_supersedes(tangine_eval_state *es) {
    tangine_graph *g = es->g;
    if (g->n_rules) memset(es->excluded, 0, g->n_rules * sizeof *es->excluded);
    for (size_t e = 0; e < g->n_supersedes; e++) {
        size_t from = g->supersedes[e].from_idx;
        tangine__calc_node(es, from, false, false);
        if (es->err != TANGINE_OK) return;
        if (es->applicability[from] > 0.0) es->excluded[g->supersedes[e].to_idx] = true;
    }
}

/* trace 버퍼 엔트리에 배제 표시를 옮긴다. 엔트리 name은 graph 소유 short_name을 차용하므로
   포인터 동일성으로 노드를 찾는다. */
static void tangine__mark_trace_excluded(tangine_eval_state *es) {
    for (size_t k = 0; k < es->n_trace; k++) {
        es->trace[k].excluded = false;
        for (size_t t = 0; t < es->g->n_rules; t++)
            if (es->trace[k].name == es->g->rules[t].short_name) {
                es->trace[k].activated = es->active[t];
                es->trace[k].excluded = es->excluded[t];
                es->trace[k].verdict = es->has_verdict[t] ? es->verdict[t] : 0;
            }
    }
}

/* Defeater가 아니고 아무도 공격하지 않는 노드가 warrant. */
static bool tangine__is_warrant(const tangine_eval_state *es, size_t i) {
    if (es->g->rules[i].strength == TANGINE_DEFEATER) return false;
    return !es->is_attacker[i];
}

/* Resolve wiring without invoking rule functions or handlers. */
tangine_status tangine__prepare(tangine_graph *g, tangine_context *ctx, tangine_eval_option o,
                                 tangine_eval_state *es, size_t *out_claim) {
    if (g->builder_err != TANGINE_OK) return g->builder_err;   /* 지연 빌더 오류 */

    if ((o.method != TANGINE_MATRIX && o.method != TANGINE_RECURSIVE) ||
        !isfinite(o.alpha) || !isfinite(o.n) || o.alpha <= 0 || o.n <= 0) {
        tangine__set_error(g, TANGINE_ERR_INVALID_ARG, "invalid method, alpha or n");
        return TANGINE_ERR_INVALID_ARG;
    }
    tangine_status st = tangine__eval_state_init(es, g, ctx);
    if (st != TANGINE_OK) return st;

    es->alpha = o.alpha;
    es->exponent = o.n;
    size_t cycle_at = 0;
    st = tangine__detect_cycle(es, &cycle_at);
    if (st == TANGINE_ERR_CYCLE && o.method == TANGINE_RECURSIVE)
        st = index_cycles(es, &cycle_at);
    if (st != TANGINE_OK) {
        if (st == TANGINE_ERR_CYCLE)
            tangine__set_error(g, TANGINE_ERR_CYCLE, "cycle detected at %s",
                          g->rules[cycle_at].name);
        tangine__eval_state_free(es);
        return st;
    }
    st = tangine__detect_supersede_cycle(g, &cycle_at);
    if (st != TANGINE_OK) {
        if (st == TANGINE_ERR_CYCLE)
            tangine__set_error(g, TANGINE_ERR_CYCLE, "supersede cycle detected at %s",
                          g->rules[cycle_at].name);
        tangine__eval_state_free(es);
        return st;
    }

    size_t claim=g->n_rules;
    for (size_t i=0;i<g->n_rules;i++) {
        for (size_t j=0;j<i;j++) if (!strcmp(g->rules[i].name,g->rules[j].name)) {
            tangine__set_error(g,TANGINE_ERR_DUPLICATE,"duplicate rule registration: %s",g->rules[i].name);
            tangine__eval_state_free(es);
            return TANGINE_ERR_DUPLICATE;
        }
        if (es->is_attacker[i]) continue;
        if (claim!=g->n_rules || !tangine__is_warrant(es,i) || strcmp(g->rules[i].role,"rule")) {
            claim=g->n_rules;
            break;
        }
        claim=i;
    }
    if (claim==g->n_rules) {
        tangine__set_error(g,TANGINE_ERR_BUILDER,"expected exactly one terminal general rule");
        tangine__eval_state_free(es);
        return TANGINE_ERR_BUILDER;
    }
    for(int k=0;k<2;k++) {
        size_t count=k?g->n_supersedes:g->n_defeats;
        const tangine_defeat_edge *edges=k?g->supersedes:g->defeats;
        for(size_t i=0;i<count;i++) for(size_t j=0;j<i;j++)
            if(edges[i].from_idx==edges[j].from_idx && edges[i].to_idx==edges[j].to_idx) {
                tangine__set_error(g,TANGINE_ERR_DUPLICATE,"duplicate edge");
                tangine__eval_state_free(es);
                return TANGINE_ERR_DUPLICATE;
            }
    }
    *out_claim=claim;
    return TANGINE_OK;
}

/* 공용 평가 본체 — tangine_graph_evaluate(full=false)와 tangine_graph_run(full=true)이 공유한다.
   성공 시 *out_res에 results, *es에 (호출자 소유) 평가 상태를 남긴다 — 호출자가 evidence를
   이관하고 tangine__eval_state_free한다. 실패 시 내부에서 es와 부분 results를 모두 정리한다.
   builder_err 체크가 여기에 있어야 tangine__run_depth가 실행하는 하위 그래프의 지연 빌더 오류도
   합성 경로에서 TANGINE_ERR_BUILDER로 보고된다. */
tangine_status tangine__evaluate_internal(tangine_graph *g, tangine_context *ctx, tangine_eval_option o,
                                bool full, tangine_results **out_res, tangine_eval_state *es) {
    *out_res = NULL;
    size_t claim;
    tangine_status st=tangine__prepare(g,ctx,o,es,&claim);
    if (st!=TANGINE_OK) return st;
    tangine_results *res = tangine__results_create(g);
    if (!res) { tangine__eval_state_free(es); return TANGINE_ERR_NOMEM; }

    {
        size_t i = claim;
        double v = tangine__calc_node(es, i, o.trace, o.duration);
        if (es->err != TANGINE_OK) {
            st = es->err;
            tangine__results_abandon(res, es);
            tangine__eval_state_free(es);
            return st;
        }
        if (!full || es->active[i]) {

            tangine_eval_result item = {
                .name     = g->rules[i].short_name,   /* graph 소유 문자열 차용 */
                .verdict  = v,
                .evidence = es->evidence[i],
                .trace    = NULL,
                .n_trace  = 0,
                .applicability = es->applicability[i],   /* a_eff */
            };
            if (o.trace) {
                tangine__resolve_supersedes(es);   /* 워런트별(리셋된) 상태에서 배제 판정 */
                if (es->err != TANGINE_OK) {
                    st = es->err;
                    tangine__results_abandon(res, es);
                    tangine__eval_state_free(es);
                    return st;
                }
                tangine__mark_trace_excluded(es);
            }
            if (o.trace && es->n_trace > 0) {
                /* trace 버퍼를 결과에 딥카피 (엔트리 배열만 — 문자열/spec은 graph 차용). */
                item.trace = tangine__memdup(es->trace, es->n_trace * sizeof *es->trace);
                if (!item.trace) {
                    tangine__results_abandon(res, es);
                    tangine__eval_state_free(es);
                    return TANGINE_ERR_NOMEM;
                }
                item.n_trace = es->n_trace;
            }
            if (!tangine__results_append(res, item)) {
                free(item.trace);
                tangine__results_abandon(res, es);
                tangine__eval_state_free(es);
                return TANGINE_ERR_NOMEM;
            }
        }
    }

    if (full) {   /* run 경로: trace 강제 off이므로 non-trace 평가로 미평가 노드를 채움 */
        for (size_t i = 0; i < g->n_rules; i++)
            if (!es->ran[i]) tangine__calc_node(es, i, false, false);
        if (es->err == TANGINE_OK) tangine__resolve_supersedes(es);   /* run trace의 excluded */
        if (es->err != TANGINE_OK) {
            st = es->err;
            tangine__results_abandon(res, es);
            tangine__eval_state_free(es);
            return st;
        }
    }

    /* evidence 이관과 es 해제는 호출자 책임 (run은 trace 조립 후 이관해야 하므로). */
    *out_res = res;
    return TANGINE_OK;
}

tangine_status tangine_graph_evaluate(tangine_graph *g, tangine_context *ctx,
                            const tangine_eval_option *opt, tangine_eval_result **out) {
    if (out) *out = NULL;
    if (!g || !ctx || !out) return TANGINE_ERR_INVALID_ARG;

    tangine_eval_option o = tangine__resolve_option(opt);

    tangine_eval_state es;
    tangine_results *res = NULL;
    tangine_status st = tangine__evaluate_internal(g, ctx, o, /*full=*/false, &res, &es);
    if (st != TANGINE_OK) return st;   /* 실패 시 es는 내부에서 이미 정리됨 */

    tangine__results_adopt_evidence(res, &es);   /* 마지막 패스 evidence 이관 */
    tangine__eval_state_free(&es);
    st = tangine__record_judgment(ctx, g->name, res);
    if (st != TANGINE_OK) {
        tangine_results_destroy(res);
        tangine__set_error(g, st, "could not record judgment");
        return st;
    }
    *out = tangine__detach_claim(res);
    return TANGINE_OK;
}

tangine_status tangine_graph_evaluate_trace(tangine_graph *g, tangine_context *ctx,
                        const tangine_eval_option *opt, tangine_eval_result **out) {
    tangine_eval_option opts=tangine__resolve_option(opt);
    opts.trace=true;
    return tangine_graph_evaluate(g,ctx,&opts,out);
}
