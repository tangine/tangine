#include "test.h"

#include <tangine/tangine.h>

/* 규칙 함수는 각각 별도 심볼 — 정체성 (fn,ud) 규약. */
static tangine_status w_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true;  *ev = NULL; return TANGINE_OK; }
static tangine_status r_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true;  *ev = NULL; return TANGINE_OK; }
static tangine_status d_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true;  *ev = NULL; return TANGINE_OK; }
static tangine_status off_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = false; *ev = NULL; return TANGINE_OK; }
static tangine_status fail_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; (void)act;    *ev = NULL; return TANGINE_ERR_RULE; }

/* 단일 warrant → verdict 1.0 */
static void test_single_warrant(void) {
    tangine_graph *g = tangine_graph_create("test");
    tangine_context *ctx = tangine_map_context_create();
    tangine_graph_rule(g, w_fn, NULL);

    tangine_eval_result *res = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, NULL, &res) == TANGINE_OK);
    ASSERT_NOT_NULL(res);
    ASSERT_NEAR(res->verdict, 1.0, 1e-9);

    tangine_eval_result_destroy(res);
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* warrant + counter → verdict 0.0 */
static void test_warrant_counter(void) {
    tangine_graph *g = tangine_graph_create("test");
    tangine_context *ctx = tangine_map_context_create();
    tangine_rule *w = tangine_graph_rule(g, w_fn, NULL);
    tangine_rule *r = tangine_graph_counter(g, r_fn, NULL);
    ASSERT_TRUE(tangine_rule_attacks(r, w) == TANGINE_OK);

    tangine_eval_result *res = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, NULL, &res) == TANGINE_OK);
    ASSERT_NOT_NULL(res);
    ASSERT_NEAR(res->verdict, 0.0, 1e-9);

    tangine_eval_result_destroy(res);
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* 보상 사슬 w←r←d → 1.0. Except(d)가 반박 r의 적용도를 0으로 게이트(r verdict -1)하므로
   r이 w에 무게를 싣지 않는다(완전 보상). Except가 r의 분모에 있던 0.1.0까지는 1/3이었다. */
static void test_compensation_chain(void) {
    tangine_graph *g = tangine_graph_create("test");
    tangine_context *ctx = tangine_map_context_create();
    tangine_rule *w = tangine_graph_rule(g, w_fn, NULL);
    tangine_rule *r = tangine_graph_counter(g, r_fn, NULL);
    tangine_rule *d = tangine_graph_except(g, d_fn, NULL);
    ASSERT_TRUE(tangine_rule_attacks(r, w) == TANGINE_OK);
    ASSERT_TRUE(tangine_rule_attacks(d, r) == TANGINE_OK);

    tangine_eval_result *res = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, NULL, &res) == TANGINE_OK);
    ASSERT_NOT_NULL(res);
    ASSERT_NEAR(res->verdict, 1.0, 1e-12);

    tangine_eval_result_destroy(res);
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* 순환 → TANGINE_ERR_CYCLE + last_error "cycle" */
static void test_cycle_detection(void) {
    tangine_graph *g = tangine_graph_create("test");
    tangine_context *ctx = tangine_map_context_create();
    tangine_rule *a = tangine_graph_rule(g, w_fn, NULL);
    tangine_rule *b = tangine_graph_counter(g, r_fn, NULL);
    ASSERT_TRUE(tangine_rule_attacks(a, b) == TANGINE_OK);
    ASSERT_TRUE(tangine_rule_attacks(b, a) == TANGINE_OK);

    tangine_eval_result *res = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, NULL, &res) == TANGINE_ERR_CYCLE);
    ASSERT_NULL(res);
    ASSERT_NOT_NULL(strstr(tangine_graph_last_error(g), "cycle"));

    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* qualifier 0.0 → verdict -1.0 */
static void test_qualifier_zero(void) {
    tangine_graph *g = tangine_graph_create("test");
    tangine_context *ctx = tangine_map_context_create();
    tangine_rule *w = tangine_graph_rule(g, w_fn, NULL);
    tangine_rule_qualifier(w, 0.0);

    tangine_eval_result *res = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, NULL, &res) == TANGINE_OK);
    ASSERT_NOT_NULL(res);
    ASSERT_NEAR(res->verdict, -1.0, 1e-9);

    tangine_eval_result_destroy(res);
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* 비활성 결론도 -1을 반환 */
static void test_inactive_rule(void) {
    tangine_graph *g = tangine_graph_create("test");
    tangine_context *ctx = tangine_map_context_create();
    tangine_graph_rule(g, off_fn, NULL);

    tangine_eval_result *res = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, NULL, &res) == TANGINE_OK);
    ASSERT_TRUE(res && res->verdict == -1);

    tangine_eval_result_destroy(res);
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* 지연 빌더 오류 → evaluate 진입 시 TANGINE_ERR_BUILDER */
static void test_builder_error_deferred(void) {
    tangine_graph *g = tangine_graph_create("test");
    tangine_context *ctx = tangine_map_context_create();
    tangine_rule *w = tangine_graph_rule(g, w_fn, NULL);
    tangine_rule_qualifier(w, 1.5);   /* 범위 위반 → builder_err 래치 */

    tangine_eval_result *res = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, NULL, &res) == TANGINE_ERR_BUILDER);
    ASSERT_NULL(res);

    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* 규칙 함수 실패 → TANGINE_ERR_RULE + "failed" 메시지 */
static void test_rule_failure(void) {
    tangine_graph *g = tangine_graph_create("test");
    tangine_context *ctx = tangine_map_context_create();
    tangine_graph_rule(g, fail_fn, NULL);

    tangine_eval_result *res = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, NULL, &res) == TANGINE_ERR_RULE);
    ASSERT_NULL(res);
    ASSERT_NOT_NULL(strstr(tangine_graph_last_error(g), "failed"));

    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* NULL 인자 → TANGINE_ERR_INVALID_ARG */
static void test_null_args(void) {
    tangine_graph *g = tangine_graph_create("test");
    tangine_context *ctx = tangine_map_context_create();
    tangine_eval_result *res = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(NULL, ctx, NULL, &res) == TANGINE_ERR_INVALID_ARG);
    ASSERT_TRUE(tangine_graph_evaluate(g, NULL, NULL, &res) == TANGINE_ERR_INVALID_ARG);
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, NULL, NULL) == TANGINE_ERR_INVALID_ARG);
    ASSERT_NULL(res);
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

static void test_wiring(void) {
    tangine_context *ctx = tangine_map_context_create();
    tangine_graph *g = tangine_graph_create("invalid");
    tangine_eval_result *out = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(g,ctx,NULL,&out)==TANGINE_ERR_BUILDER);
    tangine_rule *a=tangine_graph_counter(g,fail_fn,NULL);
    ASSERT_TRUE(tangine_graph_evaluate(g,ctx,NULL,&out)==TANGINE_ERR_BUILDER);
    tangine_rule *b=tangine_graph_rule(g,w_fn,NULL);
    tangine_rule_attacks(a,b);
    tangine_rule_attacks(a,b);
    ASSERT_TRUE(tangine_graph_evaluate_trace(g,ctx,NULL,&out)==TANGINE_ERR_DUPLICATE);
    ASSERT_NULL(out);
    ASSERT_NULL(ctx->get(ctx,"judgments"));
    tangine_graph_destroy(g);
    tangine_map_context_destroy(ctx);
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
