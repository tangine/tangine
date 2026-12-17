#include "test.h"

#include <toulmin/toulmin.h>

/* 규칙 함수는 각각 별도 심볼 — 정체성 (fn,ud) 규약. */
static toulmin_status w_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true;  *ev = NULL; return TOULMIN_OK; }
static toulmin_status r_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true;  *ev = NULL; return TOULMIN_OK; }
static toulmin_status d_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true;  *ev = NULL; return TOULMIN_OK; }
static toulmin_status off_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = false; *ev = NULL; return TOULMIN_OK; }
static toulmin_status fail_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; (void)act;    *ev = NULL; return TOULMIN_ERR_RULE; }

/* 단일 warrant → verdict 1.0 */
static void test_single_warrant(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_graph_rule(g, w_fn, NULL);

    toulmin_eval_result *res = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_OK);
    ASSERT_NOT_NULL(res);
    ASSERT_NEAR(res->verdict, 1.0, 1e-9);

    toulmin_eval_result_destroy(res);
    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

/* warrant + counter → verdict 0.0 */
static void test_warrant_counter(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_rule *w = toulmin_graph_rule(g, w_fn, NULL);
    toulmin_rule *r = toulmin_graph_counter(g, r_fn, NULL);
    ASSERT_TRUE(toulmin_rule_attacks(r, w) == TOULMIN_OK);

    toulmin_eval_result *res = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_OK);
    ASSERT_NOT_NULL(res);
    ASSERT_NEAR(res->verdict, 0.0, 1e-9);

    toulmin_eval_result_destroy(res);
    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

/* 보상 사슬 w←r←d → 1.0. Except(d)가 반박 r의 적용도를 0으로 게이트(r verdict -1)하므로
   r이 w에 무게를 싣지 않는다(완전 보상). Except가 r의 분모에 있던 0.1.0까지는 1/3이었다. */
static void test_compensation_chain(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_rule *w = toulmin_graph_rule(g, w_fn, NULL);
    toulmin_rule *r = toulmin_graph_counter(g, r_fn, NULL);
    toulmin_rule *d = toulmin_graph_except(g, d_fn, NULL);
    ASSERT_TRUE(toulmin_rule_attacks(r, w) == TOULMIN_OK);
    ASSERT_TRUE(toulmin_rule_attacks(d, r) == TOULMIN_OK);

    toulmin_eval_result *res = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_OK);
    ASSERT_NOT_NULL(res);
    ASSERT_NEAR(res->verdict, 1.0, 1e-12);

    toulmin_eval_result_destroy(res);
    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

/* 순환 → TOULMIN_ERR_CYCLE + last_error "cycle" */
static void test_cycle_detection(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_rule *a = toulmin_graph_rule(g, w_fn, NULL);
    toulmin_rule *b = toulmin_graph_counter(g, r_fn, NULL);
    ASSERT_TRUE(toulmin_rule_attacks(a, b) == TOULMIN_OK);
    ASSERT_TRUE(toulmin_rule_attacks(b, a) == TOULMIN_OK);

    toulmin_eval_result *res = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_ERR_CYCLE);
    ASSERT_NULL(res);
    ASSERT_NOT_NULL(strstr(toulmin_graph_last_error(g), "cycle"));

    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

/* qualifier 0.0 → verdict -1.0 */
static void test_qualifier_zero(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_rule *w = toulmin_graph_rule(g, w_fn, NULL);
    toulmin_rule_qualifier(w, 0.0);

    toulmin_eval_result *res = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_OK);
    ASSERT_NOT_NULL(res);
    ASSERT_NEAR(res->verdict, -1.0, 1e-9);

    toulmin_eval_result_destroy(res);
    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

/* 비활성 결론도 -1을 반환 */
static void test_inactive_rule(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_graph_rule(g, off_fn, NULL);

    toulmin_eval_result *res = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_OK);
    ASSERT_TRUE(res && res->verdict == -1);

    toulmin_eval_result_destroy(res);
    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

/* 지연 빌더 오류 → evaluate 진입 시 TOULMIN_ERR_BUILDER */
static void test_builder_error_deferred(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_rule *w = toulmin_graph_rule(g, w_fn, NULL);
    toulmin_rule_qualifier(w, 1.5);   /* 범위 위반 → builder_err 래치 */

    toulmin_eval_result *res = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_ERR_BUILDER);
    ASSERT_NULL(res);

    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

/* 규칙 함수 실패 → TOULMIN_ERR_RULE + "failed" 메시지 */
static void test_rule_failure(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_graph_rule(g, fail_fn, NULL);

    toulmin_eval_result *res = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_ERR_RULE);
    ASSERT_NULL(res);
    ASSERT_NOT_NULL(strstr(toulmin_graph_last_error(g), "failed"));

    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

/* NULL 인자 → TOULMIN_ERR_INVALID_ARG */
static void test_null_args(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_eval_result *res = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(NULL, ctx, NULL, &res) == TOULMIN_ERR_INVALID_ARG);
    ASSERT_TRUE(toulmin_graph_evaluate(g, NULL, NULL, &res) == TOULMIN_ERR_INVALID_ARG);
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, NULL) == TOULMIN_ERR_INVALID_ARG);
    ASSERT_NULL(res);
    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

static void test_wiring(void) {
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_graph *g = toulmin_graph_create("invalid");
    toulmin_eval_result *out = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g,ctx,NULL,&out)==TOULMIN_ERR_BUILDER);
    toulmin_rule *a=toulmin_graph_counter(g,fail_fn,NULL);
    ASSERT_TRUE(toulmin_graph_evaluate(g,ctx,NULL,&out)==TOULMIN_ERR_BUILDER);
    toulmin_rule *b=toulmin_graph_rule(g,w_fn,NULL);
    toulmin_rule_attacks(a,b);
    toulmin_rule_attacks(a,b);
    ASSERT_TRUE(toulmin_graph_evaluate_trace(g,ctx,NULL,&out)==TOULMIN_ERR_DUPLICATE);
    ASSERT_NULL(out);
    ASSERT_NULL(ctx->get(ctx,"judgments"));
    toulmin_graph_destroy(g);
    toulmin_map_context_destroy(ctx);
}

void test_evaluate(void) {
    test_wiring();
    test_single_warrant();
    test_warrant_counter();
    test_compensation_chain();
    test_cycle_detection();
    test_qualifier_zero();
    test_inactive_rule();
    test_builder_error_deferred();
    test_rule_failure();
    test_null_args();
}
