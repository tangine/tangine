#include "test.h"

#include <toulmin/toulmin.h>

static toulmin_status ew_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true;  *ev = NULL; return TOULMIN_OK; }
static toulmin_status er_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true;  *ev = NULL; return TOULMIN_OK; }
static toulmin_status ed_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true;  *ev = NULL; return TOULMIN_OK; }
static toulmin_status eoff_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = false; *ev = NULL; return TOULMIN_OK; }

/* verdict 1.0 결과 그래프. */
static toulmin_graph *make_v1(void) {
    toulmin_graph *g = toulmin_graph_create("v1");
    toulmin_graph_rule(g, ew_fn, NULL);
    return g;
}
/* verdict 1/3 결과 그래프 (보상 사슬 w←r←d, 강도 0.25 Except).
   반박 r의 적용도 0.75 → r verdict 0.5 → w = 1/3. 강도 1이면 r이 완전히 게이트되어 w = 1.0. */
static toulmin_graph *make_v13(void) {
    toulmin_graph *g = toulmin_graph_create("v13");
    toulmin_rule *w = toulmin_graph_rule(g, ew_fn, NULL);
    toulmin_rule *r = toulmin_graph_counter(g, er_fn, NULL);
    toulmin_rule *d = toulmin_graph_except(g, ed_fn, NULL);
    toulmin_rule_attacks(r, w);
    toulmin_rule_attacks_with_force(d, r, 0.25);
    return g;
}
/* 결과 0건 그래프 (비활성 규칙). */
static toulmin_graph *make_empty(void) {
    toulmin_graph *g = toulmin_graph_create("empty");
    toulmin_graph_rule(g, eoff_fn, NULL);
    return g;
}

static toulmin_eval_result *eval_of(toulmin_graph *g, toulmin_context *ctx) {
    toulmin_eval_result *res = NULL;
    toulmin_graph_evaluate(g, ctx, NULL, &res);
    return res;
}

static void test_expectations(void) {
    toulmin_context *ctx = toulmin_map_context_create();
    char why[160];

    toulmin_graph *g1 = make_v1();
    toulmin_eval_result *res_v1 = eval_of(g1, ctx);
    ASSERT_TRUE(toulmin_expect_check(res_v1, toulmin_verdict_above(0.5), why, sizeof why) == TOULMIN_OK);
    ASSERT_TRUE(toulmin_expect_check(res_v1, toulmin_verdict_at_most(0.5), why, sizeof why) != TOULMIN_OK);
    ASSERT_TRUE(toulmin_expect_check(res_v1, toulmin_verdict_between(0.9, 1.1), why, sizeof why) == TOULMIN_OK);
    ASSERT_TRUE(toulmin_expect_check(res_v1, toulmin_no_result(), why, sizeof why) != TOULMIN_OK);
    /* errbuf NULL 허용 */
    ASSERT_TRUE(toulmin_expect_check(res_v1, toulmin_verdict_at_most(0.5), NULL, 0) != TOULMIN_OK);

    toulmin_graph *g13 = make_v13();
    toulmin_eval_result *res_v13 = eval_of(g13, ctx);
    ASSERT_TRUE(toulmin_expect_check(res_v13, toulmin_verdict_between(0.0, 0.5), why, sizeof why) == TOULMIN_OK);
    ASSERT_TRUE(toulmin_expect_check(res_v13, toulmin_verdict_above(0.5), why, sizeof why) != TOULMIN_OK);

    toulmin_graph *ge = make_empty();
    toulmin_eval_result *res_empty = eval_of(ge, ctx);
    ASSERT_TRUE(toulmin_expect_check(res_empty, toulmin_verdict_at_most(-1), why, sizeof why) == TOULMIN_OK);
    ASSERT_TRUE(toulmin_expect_check(res_empty, toulmin_verdict_above(0.0), why, sizeof why) != TOULMIN_OK);

    toulmin_eval_result_destroy(res_v1);
    toulmin_eval_result_destroy(res_v13);
    toulmin_eval_result_destroy(res_empty);
    toulmin_graph_destroy(g1);
    toulmin_graph_destroy(g13);
    toulmin_graph_destroy(ge);
    toulmin_map_context_destroy(ctx);
}

/* 테이블 주도: 통과 케이스 묶음 + 실패 케이스 검출. */
static void test_run_cases(void) {
    toulmin_graph *g = make_v1();   /* 항상 verdict 1.0 */
    char why[256];

    toulmin_test_case ok_cases[] = {
        { .name = "above",   .ctx = NULL, .opt = NULL, .expect = toulmin_verdict_above(0.9) },
        { .name = "between", .ctx = NULL, .opt = NULL, .expect = toulmin_verdict_between(0.5, 1.5) },
    };
    ASSERT_TRUE(toulmin_run_cases(g, ok_cases, 2, why, sizeof why) == TOULMIN_OK);

    toulmin_test_case bad_cases[] = {
        { .name = "wrong", .ctx = NULL, .opt = NULL, .expect = toulmin_verdict_at_most(0.0) },
    };
    why[0] = '\0';
    ASSERT_TRUE(toulmin_run_cases(g, bad_cases, 1, why, sizeof why) != TOULMIN_OK);
    ASSERT_NOT_NULL(strstr(why, "wrong"));   /* "[wrong] ..." 케이스명 포함 */

    toulmin_graph_destroy(g);
}

void test_expect_and_cases(void) {
    test_expectations();
    test_run_cases();
}
