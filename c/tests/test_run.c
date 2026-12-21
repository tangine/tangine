#include "test.h"

#include <tangine/tangine.h>

#include <stdbool.h>
#include <stdlib.h>

/* 각 규칙 함수는 별도 심볼 — 정체성 (fn,ud) 규약. */
static tangine_status ra_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TANGINE_OK; }
static tangine_status rb_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TANGINE_OK; }
static tangine_status tangine_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TANGINE_OK; }

/* 핸들러 클로저 대체: user_data로 bool 플래그 주소 전달. */
static tangine_status mark_ran(const tangine_trace_entry *self, const tangine_trace *t, void *ud)
{ (void)self; (void)t; *(bool *)ud = true; return TANGINE_OK; }

/* 항상 실패하는 핸들러. */
static tangine_status fail_handler(const tangine_trace_entry *self, const tangine_trace *t, void *ud)
{ (void)self; (void)t; (void)ud; return TANGINE_ERR_RULE; }

/* w(Active) + w2(counter에 패배: verdict 0) — w의 핸들러만 발화한다. */
static void test_run_on_active_only(void) {
    tangine_graph *g = tangine_graph_create("g");
    tangine_context *ctx = tangine_map_context_create();
    tangine_rule *w  = tangine_graph_rule(g, ra_fn, NULL);
    tangine_rule *w2 = tangine_graph_rule(g, rb_fn, NULL);
    tangine_rule *c  = tangine_graph_counter(g, tangine_fn, NULL);
    tangine_rule_attacks_with_force(w2,w,0);
    ASSERT_TRUE(tangine_rule_attacks(c, w2) == TANGINE_OK);   /* w2 verdict → 0 */

    bool w_ran = false, w2_ran = false;
    tangine_rule_run_on(w, mark_ran, &w_ran);
    tangine_rule_run_on(w2, mark_ran, &w2_ran);

    tangine_run_result *rr = NULL;
    ASSERT_TRUE(tangine_graph_run(g, ctx, NULL, &rr) == TANGINE_OK);
    ASSERT_TRUE(w_ran);
    ASSERT_FALSE(w2_ran);   /* w2 defeated → not Active → 미발화 */

    tangine_run_result_destroy(rr);
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* trace: 전 노드 등록 순서(inactive 포함), ground == ctx(동일 포인터), verdict == 평가값. */
static void test_run_trace_fields(void) {
    tangine_graph *g = tangine_graph_create("g");
    tangine_context *ctx = tangine_map_context_create();
    tangine_rule *w  = tangine_graph_rule(g, ra_fn, NULL);
    tangine_rule *w2 = tangine_graph_rule(g, rb_fn, NULL);
    tangine_rule *c  = tangine_graph_counter(g, tangine_fn, NULL);
    tangine_rule_attacks_with_force(w2,w,0);
    ASSERT_TRUE(tangine_rule_attacks(c, w2) == TANGINE_OK);

    tangine_run_result *rr = NULL;
    ASSERT_TRUE(tangine_graph_run(g, ctx, NULL, &rr) == TANGINE_OK);
    const tangine_trace *tr = tangine_run_result_trace(rr);

    size_t n; const tangine_trace_entry *all = tangine_trace_all(tr, &n);
    ASSERT_TRUE(n == 3);                     /* 전 노드 — inactive w2 포함 */
    ASSERT_PTR_EQ(tangine_trace_ctx(tr), ctx);
    for (size_t i = 0; i < n; i++) {
        ASSERT_PTR_EQ(all[i].ground, ctx);   /* 전 entry 동일 ctx */
        ASSERT_TRUE(all[i].duration_ms == 0.0);
    }

    /* tangine_trace_get: no-spec 규칙은 full name == short name → tangine_rule_id로 조회 */
    const tangine_trace_entry *we = tangine_trace_get(tr, tangine_rule_id(w));
    ASSERT_NOT_NULL(we);
    if (we) ASSERT_NEAR(we->verdict, 1.0, 1e-9);

    const tangine_trace_entry *w2e = tangine_trace_get(tr, tangine_rule_id(w2));
    ASSERT_NOT_NULL(w2e);
    if (w2e) {
        ASSERT_TRUE(w2e->activated);         /* 실행은 되었으나 */
        ASSERT_NEAR(w2e->verdict, 0.0, 1e-9);/* 패배 → verdict 0 → not Active */
    }
    ASSERT_NULL(tangine_trace_get(tr, "no-such-node"));

    tangine_run_result_destroy(rr);
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* 실패 핸들러 → TANGINE_ERR_HANDLER, *out은 유효(trace 검시 가능), 메시지에 노드 이름. */
static void test_run_handler_error(void) {
    tangine_graph *g = tangine_graph_create("g");
    tangine_context *ctx = tangine_map_context_create();
    tangine_rule *w = tangine_graph_rule(g, ra_fn, NULL);
    tangine_rule_run_on(w, fail_handler, NULL);

    tangine_run_result *rr = NULL;
    ASSERT_TRUE(tangine_graph_run(g, ctx, NULL, &rr) == TANGINE_ERR_HANDLER);
    ASSERT_NOT_NULL(rr);                     /* 부분 결과 반환 — destroy 필요 */
    ASSERT_TRUE(strstr(tangine_graph_last_error(g), "handler failed") != NULL);
    if (rr) {
        const tangine_trace *tr = tangine_run_result_trace(rr);
        size_t n; tangine_trace_all(tr, &n);
        ASSERT_TRUE(n == 1);                 /* trace 검시 가능 */
    }

    tangine_run_result_destroy(rr);
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* run_on이 등록된 그래프에서 tangine_graph_evaluate → 핸들러 미발화(Evaluate는 순수). */
static void test_evaluate_pure(void) {
    tangine_graph *g = tangine_graph_create("g");
    tangine_context *ctx = tangine_map_context_create();
    tangine_rule *w = tangine_graph_rule(g, ra_fn, NULL);
    bool ran = false;
    tangine_rule_run_on(w, mark_ran, &ran);

    tangine_eval_result *res = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, NULL, &res) == TANGINE_OK);
    ASSERT_FALSE(ran);                       /* Evaluate는 핸들러를 발화하지 않음 */
    ASSERT_NOT_NULL(res);

    tangine_eval_result_destroy(res);
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* 66개 그래프 선형 사슬(순환 없음) → 깊이 백스톱 TANGINE_ERR_RUN_DEPTH. */
static void test_run_depth_guard(void) {
    enum { N = 66 };
    tangine_graph *gs[N];
    for (int i = 0; i < N; i++) gs[i] = tangine_graph_create("chain");
    for (int i = 0; i < N; i++) {
        tangine_rule *r = tangine_graph_rule(gs[i], ra_fn, NULL);   /* 항상 Active */
        if (i + 1 < N) tangine_rule_run(r, gs[i + 1]);         /* 다음 그래프로 실행 간선 */
    }

    tangine_context *ctx = tangine_map_context_create();
    tangine_run_result *rr = NULL;
    ASSERT_TRUE(tangine_graph_run(gs[0], ctx, NULL, &rr) == TANGINE_ERR_RUN_DEPTH);
    if (rr) tangine_run_result_destroy(rr);       /* 최상위 rr은 유효 — 정리 */

    tangine_map_context_destroy(ctx);
    for (int i = 0; i < N; i++) tangine_graph_destroy(gs[i]);  /* 하위는 차용 — 개별 해제 */
}

void test_run(void) {
    test_run_on_active_only();
    test_run_trace_fields();
    test_run_handler_error();
    test_evaluate_pure();
    test_run_depth_guard();
}
