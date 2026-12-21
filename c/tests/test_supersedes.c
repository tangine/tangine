#include "test.h"

#include <tangine/tangine.h>

/* 0.3.0 배제(supersede): 배제자의 적용도 a_eff > 0일 때만 대상을 크리스프하게 배제한다.
   네 포트 공통 VIP 시나리오 — vip가 general을 배제한다. 예외 게이트는 반영하고 반박은
   반영하지 않는다. (Go run_supersedes_except_gate_test.go / run_supersedes_chain_test.go 대응) */

/* 항상 해당하는 bool 규칙. 정체성 키가 (fn, user_data)라 user_data로 규칙을 구분한다. */
static tangine_status sup_true_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TANGINE_OK; }

static int TAG_GENERAL, TAG_VIP, TAG_SUSPENDED, TAG_DISPUTED, TAG_X, TAG_Y, TAG_Z;

enum vip_wire { WIRE_NONE, WIRE_EXCEPT_FULL, WIRE_EXCEPT_HALF, WIRE_COUNTER };

/* general(0) ← supersede ← vip(1), 그다음 wire대로 공격자(2)를 붙인다. */
static tangine_graph *build_vip(enum vip_wire wire) {
    tangine_graph *g = tangine_graph_create("vip");
    tangine_rule *general = tangine_graph_rule(g, sup_true_fn, &TAG_GENERAL);
    tangine_rule *vip = tangine_graph_rule(g, sup_true_fn, &TAG_VIP);
    tangine_rule_attacks_with_force(general,vip,0);
    ASSERT_TRUE(tangine_rule_supersedes(vip, general) == TANGINE_OK);
    if (wire == WIRE_EXCEPT_FULL)
        tangine_rule_attacks(tangine_graph_except(g, sup_true_fn, &TAG_SUSPENDED), vip);
    else if (wire == WIRE_EXCEPT_HALF)
        tangine_rule_attacks_with_force(tangine_graph_except(g, sup_true_fn, &TAG_SUSPENDED), vip, 0.5);
    else if (wire == WIRE_COUNTER)
        tangine_rule_attacks(tangine_graph_counter(g, sup_true_fn, &TAG_DISPUTED), vip);
    return g;
}

static void check_vip(enum vip_wire wire, double vip_verdict, double vip_a_eff, bool want_excluded) {
    tangine_graph *g = build_vip(wire);
    tangine_context *ctx = tangine_map_context_create();

    tangine_run_result *rr = NULL;
    ASSERT_TRUE(tangine_graph_run(g, ctx, NULL, &rr) == TANGINE_OK);
    size_t n = 0;
    const tangine_trace_entry *e = tangine_trace_all(tangine_run_result_trace(rr), &n);
    ASSERT_TRUE(n >= 2);
    ASSERT_TRUE(e[0].excluded == want_excluded);   /* general */
    ASSERT_NEAR(e[0].verdict, 1.0, 1e-12);         /* 보고 전용 */
    ASSERT_FALSE(e[1].excluded);                   /* vip 자신 */
    ASSERT_TRUE(e[1].activated);
    ASSERT_NEAR(e[1].verdict, vip_verdict, 1e-12);
    size_t nr = 0;
    const tangine_eval_result *items = tangine_results_items(tangine_run_result_results(rr), &nr);
    ASSERT_TRUE(nr == 1);                           /* general, vip (등록 순서) */
    if (nr == 1) ASSERT_NEAR(items->applicability, vip_a_eff, 1e-12);
    tangine_run_result_destroy(rr);

    tangine_eval_result *res = NULL;
    tangine_eval_option opt = { TANGINE_MATRIX, true, false, 0, 0 };
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, &opt, &res) == TANGINE_OK);
    ASSERT_TRUE(res && res->n_trace >= 2);
    if (res) ASSERT_TRUE(res->trace[1].excluded == want_excluded);
    tangine_eval_result_destroy(res);

    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

/* x ⊐ y ⊐ z 사슬. 배제된 y도 z를 배제한다. x가 예외로 완전히 막히면 x의 배제만 풀린다. */
static void check_chain(bool gate_x, bool want_y, bool want_z) {
    tangine_graph *g = tangine_graph_create("chain");
    tangine_rule *z = tangine_graph_rule(g, sup_true_fn, &TAG_Z);
    tangine_rule *y = tangine_graph_rule(g, sup_true_fn, &TAG_Y);
    tangine_rule *x = tangine_graph_rule(g, sup_true_fn, &TAG_X);
    tangine_rule_attacks_with_force(x,y,0);
    tangine_rule_attacks_with_force(y,z,0);
    tangine_rule_supersedes(x, y);
    tangine_rule_supersedes(y, z);
    if (gate_x) tangine_rule_attacks(tangine_graph_except(g, sup_true_fn, &TAG_SUSPENDED), x);
    tangine_context *ctx = tangine_map_context_create();
    tangine_run_result *rr = NULL;
    ASSERT_TRUE(tangine_graph_run(g, ctx, NULL, &rr) == TANGINE_OK);
    size_t n = 0;
    const tangine_trace_entry *e = tangine_trace_all(tangine_run_result_trace(rr), &n);
    ASSERT_TRUE(n >= 3);
    if (n >= 3) {
        ASSERT_TRUE(e[0].excluded == want_z);
        ASSERT_TRUE(e[1].excluded == want_y);
        ASSERT_FALSE(e[2].excluded);
    }
    tangine_run_result_destroy(rr);
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
}

static void check_cycle_and_args(void) {
    tangine_graph *g = tangine_graph_create("cycle");
    tangine_rule *a = tangine_graph_rule(g, sup_true_fn, &TAG_X);
    tangine_rule *b = tangine_graph_rule(g, sup_true_fn, &TAG_Y);
    tangine_rule_supersedes(a, b);
    tangine_rule_supersedes(b, a);
    tangine_context *ctx = tangine_map_context_create();
    tangine_eval_result *res = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, NULL, &res) == TANGINE_ERR_CYCLE);
    ASSERT_NULL(res);
    ASSERT_TRUE(strstr(tangine_graph_last_error(g), "supersede cycle detected") != NULL);
    ASSERT_TRUE(tangine_rule_supersedes(NULL, b) == TANGINE_ERR_INVALID_ARG);
    ASSERT_TRUE(tangine_rule_supersedes(a, NULL) == TANGINE_ERR_INVALID_ARG);
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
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
