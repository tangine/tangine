#include "test.h"

#include <toulmin/toulmin.h>

/* 0.3.0 배제(supersede): 배제자의 적용도 a_eff > 0일 때만 대상을 크리스프하게 배제한다.
   네 포트 공통 VIP 시나리오 — vip가 general을 배제한다. 예외 게이트는 반영하고 반박은
   반영하지 않는다. (Go run_supersedes_except_gate_test.go / run_supersedes_chain_test.go 대응) */

/* 항상 해당하는 bool 규칙. 정체성 키가 (fn, user_data)라 user_data로 규칙을 구분한다. */
static toulmin_status sup_true_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TOULMIN_OK; }

static int TAG_GENERAL, TAG_VIP, TAG_SUSPENDED, TAG_DISPUTED, TAG_X, TAG_Y, TAG_Z;

enum vip_wire { WIRE_NONE, WIRE_EXCEPT_FULL, WIRE_EXCEPT_HALF, WIRE_COUNTER };

/* general(0) ← supersede ← vip(1), 그다음 wire대로 공격자(2)를 붙인다. */
static toulmin_graph *build_vip(enum vip_wire wire) {
    toulmin_graph *g = toulmin_graph_create("vip");
    toulmin_rule *general = toulmin_graph_rule(g, sup_true_fn, &TAG_GENERAL);
    toulmin_rule *vip = toulmin_graph_rule(g, sup_true_fn, &TAG_VIP);
    toulmin_rule_attacks_with_force(general,vip,0);
    ASSERT_TRUE(toulmin_rule_supersedes(vip, general) == TOULMIN_OK);
    if (wire == WIRE_EXCEPT_FULL)
        toulmin_rule_attacks(toulmin_graph_except(g, sup_true_fn, &TAG_SUSPENDED), vip);
    else if (wire == WIRE_EXCEPT_HALF)
        toulmin_rule_attacks_with_force(toulmin_graph_except(g, sup_true_fn, &TAG_SUSPENDED), vip, 0.5);
    else if (wire == WIRE_COUNTER)
        toulmin_rule_attacks(toulmin_graph_counter(g, sup_true_fn, &TAG_DISPUTED), vip);
    return g;
}

static void check_vip(enum vip_wire wire, double vip_verdict, double vip_a_eff, bool want_excluded) {
    toulmin_graph *g = build_vip(wire);
    toulmin_context *ctx = toulmin_map_context_create();

    toulmin_run_result *rr = NULL;
    ASSERT_TRUE(toulmin_graph_run(g, ctx, NULL, &rr) == TOULMIN_OK);
    size_t n = 0;
    const toulmin_trace_entry *e = toulmin_trace_all(toulmin_run_result_trace(rr), &n);
    ASSERT_TRUE(n >= 2);
    ASSERT_TRUE(e[0].excluded == want_excluded);   /* general */
    ASSERT_NEAR(e[0].verdict, 1.0, 1e-12);         /* 보고 전용 */
    ASSERT_FALSE(e[1].excluded);                   /* vip 자신 */
    ASSERT_TRUE(e[1].activated);
    ASSERT_NEAR(e[1].verdict, vip_verdict, 1e-12);
    size_t nr = 0;
    const toulmin_eval_result *items = toulmin_results_items(toulmin_run_result_results(rr), &nr);
    ASSERT_TRUE(nr == 1);                           /* general, vip (등록 순서) */
    if (nr == 1) ASSERT_NEAR(items->applicability, vip_a_eff, 1e-12);
    toulmin_run_result_destroy(rr);

    toulmin_eval_result *res = NULL;
    toulmin_eval_option opt = { TOULMIN_MATRIX, true, false, 0, 0, 0 };
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, &opt, &res) == TOULMIN_OK);
    ASSERT_TRUE(res && res->n_trace >= 2);
    if (res) ASSERT_TRUE(res->trace[1].excluded == want_excluded);
    toulmin_eval_result_destroy(res);

    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

/* x ⊐ y ⊐ z 사슬. 배제된 y도 z를 배제한다. x가 예외로 완전히 막히면 x의 배제만 풀린다. */
static void check_chain(bool gate_x, bool want_y, bool want_z) {
    toulmin_graph *g = toulmin_graph_create("chain");
    toulmin_rule *z = toulmin_graph_rule(g, sup_true_fn, &TAG_Z);
    toulmin_rule *y = toulmin_graph_rule(g, sup_true_fn, &TAG_Y);
    toulmin_rule *x = toulmin_graph_rule(g, sup_true_fn, &TAG_X);
    toulmin_rule_attacks_with_force(x,y,0);
    toulmin_rule_attacks_with_force(y,z,0);
    toulmin_rule_supersedes(x, y);
    toulmin_rule_supersedes(y, z);
    if (gate_x) toulmin_rule_attacks(toulmin_graph_except(g, sup_true_fn, &TAG_SUSPENDED), x);
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_run_result *rr = NULL;
    ASSERT_TRUE(toulmin_graph_run(g, ctx, NULL, &rr) == TOULMIN_OK);
    size_t n = 0;
    const toulmin_trace_entry *e = toulmin_trace_all(toulmin_run_result_trace(rr), &n);
    ASSERT_TRUE(n >= 3);
    if (n >= 3) {
        ASSERT_TRUE(e[0].excluded == want_z);
        ASSERT_TRUE(e[1].excluded == want_y);
        ASSERT_FALSE(e[2].excluded);
    }
    toulmin_run_result_destroy(rr);
    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

static void check_cycle_and_args(void) {
    toulmin_graph *g = toulmin_graph_create("cycle");
    toulmin_rule *a = toulmin_graph_rule(g, sup_true_fn, &TAG_X);
    toulmin_rule *b = toulmin_graph_rule(g, sup_true_fn, &TAG_Y);
    toulmin_rule_supersedes(a, b);
    toulmin_rule_supersedes(b, a);
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_eval_result *res = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_ERR_CYCLE);
    ASSERT_NULL(res);
    ASSERT_TRUE(strstr(toulmin_graph_last_error(g), "supersede cycle detected") != NULL);
    ASSERT_TRUE(toulmin_rule_supersedes(NULL, b) == TOULMIN_ERR_INVALID_ARG);
    ASSERT_TRUE(toulmin_rule_supersedes(a, NULL) == TOULMIN_ERR_INVALID_ARG);
    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

void test_supersedes(void) {
    check_vip(WIRE_NONE,         1.0, 1.0, true);    /* 예외 없음: 기존과 같음 */
    check_vip(WIRE_EXCEPT_FULL, -1.0, 0.0, false);   /* 예외가 완전히 막음: 배제 안 됨 */
    check_vip(WIRE_EXCEPT_HALF,  0.0, 0.5, true);    /* 예외 force 0.5: a_eff 0.5 > 0 */
    check_vip(WIRE_COUNTER,      0.0, 1.0, true);    /* 반박: 배제 유지 */
    check_chain(false, true, true);
    check_chain(true, false, true);
    check_cycle_and_args();
}
