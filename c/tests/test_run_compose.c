#include "test.h"

#include <tangine/tangine.h>

#include <stdbool.h>
#include <stdlib.h>

static tangine_status pw_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TANGINE_OK; }
static tangine_status sub_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TANGINE_OK; }
static tangine_status g1_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TANGINE_OK; }
static tangine_status g2_fn(tangine_context *c, tangine_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TANGINE_OK; }

static tangine_status mark_ran(const tangine_trace_entry *self, const tangine_trace *t, void *ud)
{ (void)self; (void)t; *(bool *)ud = true; return TANGINE_OK; }

/* ctx가 아래로 흐르는지 확인: 기대 ctx와 tangine_trace_ctx(t)가 같은 포인터여야 한다. */
static tangine_context *g_expected_ctx = NULL;
static bool        g_ctx_ok = false;
static tangine_status check_ctx(const tangine_trace_entry *self, const tangine_trace *t, void *ud)
{ (void)self; (void)ud; g_ctx_ok = (tangine_trace_ctx(t) == g_expected_ctx); return TANGINE_OK; }

/* 발화 순서 기록: 핸들러 먼저(1) → 하위 그래프 나중(2). */
static int g_seq = 0;
static int g_parent_seq = 0, g_sub_seq = 0;
static tangine_status rec_parent(const tangine_trace_entry *self, const tangine_trace *t, void *ud)
{ (void)self; (void)t; (void)ud; g_parent_seq = ++g_seq; return TANGINE_OK; }
static tangine_status rec_sub(const tangine_trace_entry *self, const tangine_trace *t, void *ud)
{ (void)self; (void)t; (void)ud; g_sub_seq = ++g_seq; return TANGINE_OK; }

/* 부모 w Active → tangine_rule_run(w, sub) → sub의 핸들러 발화 + ctx 아래로 전달. */
static void test_run_compose_basic(void) {
    tangine_context *ctx = tangine_map_context_create();
    g_expected_ctx = ctx;
    g_ctx_ok = false;

    tangine_graph *sub = tangine_graph_create("sub");
    bool sub_ran = false;
    tangine_rule *sr = tangine_graph_rule(sub, sub_fn, NULL);
    tangine_rule_run_on(sr, mark_ran, &sub_ran);
    /* 두 번째 핸들러로 ctx 흐름 확인 (같은 노드에 하나만 → 별 규칙 필요) */

    tangine_graph *g = tangine_graph_create("g");
    tangine_rule *w = tangine_graph_rule(g, pw_fn, NULL);
    tangine_rule_run_on(w, check_ctx, NULL);   /* 부모 노드에서 ctx 확인 */
    tangine_rule_run(w, sub);

    tangine_run_result *rr = NULL;
    ASSERT_TRUE(tangine_graph_run(g, ctx, NULL, &rr) == TANGINE_OK);
    ASSERT_TRUE(sub_ran);                 /* 하위 그래프 핸들러 발화 */
    ASSERT_TRUE(g_ctx_ok);                /* ctx가 그대로 흐름 */

    tangine_run_result_destroy(rr);
    tangine_graph_destroy(g);
    tangine_graph_destroy(sub);                /* 하위는 차용 — 개별 해제 */
    tangine_map_context_destroy(ctx);
}

/* 하위 그래프가 Run되어도 부모 results의 verdict는 1.0 그대로(격리). */
static void test_run_compose_verdict_isolation(void) {
    tangine_context *ctx = tangine_map_context_create();
    tangine_graph *sub = tangine_graph_create("sub");
    bool sub_ran = false;
    tangine_rule_run_on(tangine_graph_rule(sub, sub_fn, NULL), mark_ran, &sub_ran);

    tangine_graph *g = tangine_graph_create("g");
    tangine_rule *w = tangine_graph_rule(g, pw_fn, NULL);
    tangine_rule_run(w, sub);

    tangine_run_result *rr = NULL;
    ASSERT_TRUE(tangine_graph_run(g, ctx, NULL, &rr) == TANGINE_OK);
    size_t n; const tangine_eval_result *items = tangine_results_items(tangine_run_result_results(rr), &n);
    ASSERT_TRUE(n == 1);                   /* 부모 워런트 1건 — 하위 결과는 안 샘 */
    if (n == 1) ASSERT_NEAR(items[0].verdict, 1.0, 1e-9);
    ASSERT_TRUE(sub_ran);

    tangine_run_result_destroy(rr);
    tangine_graph_destroy(g);
    tangine_graph_destroy(sub);
    tangine_map_context_destroy(ctx);
}

/* 핸들러 먼저, 하위 그래프 나중 (노드당 (a) run_on → (b) run_graph). */
static void test_run_compose_handler_then_sub(void) {
    tangine_context *ctx = tangine_map_context_create();
    g_seq = 0; g_parent_seq = 0; g_sub_seq = 0;

    tangine_graph *sub = tangine_graph_create("sub");
    tangine_rule_run_on(tangine_graph_rule(sub, sub_fn, NULL), rec_sub, NULL);

    tangine_graph *g = tangine_graph_create("g");
    tangine_rule *w = tangine_graph_rule(g, pw_fn, NULL);
    tangine_rule_run_on(w, rec_parent, NULL);
    tangine_rule_run(w, sub);

    tangine_run_result *rr = NULL;
    ASSERT_TRUE(tangine_graph_run(g, ctx, NULL, &rr) == TANGINE_OK);
    ASSERT_TRUE(g_parent_seq == 1);       /* 핸들러 먼저 */
    ASSERT_TRUE(g_sub_seq == 2);          /* 하위 그래프 나중 */

    tangine_run_result_destroy(rr);
    tangine_graph_destroy(g);
    tangine_graph_destroy(sub);
    tangine_map_context_destroy(ctx);
}

/* g1 노드 →run→ g2, g2 노드 →run→ g1 → TANGINE_ERR_RUN_CYCLE. */
static void test_run_cycle_detection(void) {
    tangine_context *ctx = tangine_map_context_create();
    tangine_graph *g1 = tangine_graph_create("g1");
    tangine_graph *g2 = tangine_graph_create("g2");
    tangine_rule_run(tangine_graph_rule(g1, g1_fn, NULL), g2);
    tangine_rule_run(tangine_graph_rule(g2, g2_fn, NULL), g1);

    tangine_run_result *rr = NULL;
    ASSERT_TRUE(tangine_graph_run(g1, ctx, NULL, &rr) == TANGINE_ERR_RUN_CYCLE);
    ASSERT_NULL(rr);                      /* 디스패치 이전 실패 → *out NULL */
    ASSERT_TRUE(strstr(tangine_graph_last_error(g1), "run cycle") != NULL);

    tangine_graph_destroy(g1);
    tangine_graph_destroy(g2);
    tangine_map_context_destroy(ctx);
}

/* tangine_rule_run(w, NULL) → 지연 빌더 오류 → tangine_graph_run은 TANGINE_ERR_BUILDER. */
static void test_run_nil_subgraph(void) {
    tangine_context *ctx = tangine_map_context_create();
    tangine_graph *g = tangine_graph_create("g");
    tangine_rule *w = tangine_graph_rule(g, pw_fn, NULL);
    tangine_rule_run(w, NULL);                 /* 지연 오류 */

    tangine_run_result *rr = NULL;
    ASSERT_TRUE(tangine_graph_run(g, ctx, NULL, &rr) == TANGINE_ERR_BUILDER);
    ASSERT_NULL(rr);

    tangine_graph_destroy(g);
    tangine_map_context_destroy(ctx);
}

static tangine_status counted(tangine_context *c,tangine_spec *const *s,size_t n,void *ud,bool *act,void **ev) {
    (void)c;(void)s;(void)n;
    ++*(int *)ud;
    *act=true;
    *ev=NULL;
    return TANGINE_OK;
}

static void test_invalid_descendant(void) {
    int calls=0;
    bool fired=false;
    tangine_graph *g=tangine_graph_create("parent"), *child=tangine_graph_create("child"), *leaf=tangine_graph_create("leaf");
    tangine_context *ctx=tangine_map_context_create();
    tangine_rule *root=tangine_graph_rule(g,counted,&calls);
    tangine_rule_run_on(root,mark_ran,&fired);
    tangine_rule_run(root,child);
    tangine_rule_run(tangine_graph_rule(child,sub_fn,NULL),leaf);
    tangine_rule *a=tangine_graph_rule(leaf,g1_fn,NULL);
    tangine_rule *b=tangine_graph_rule(leaf,g2_fn,NULL);
    tangine_run_result *rr=NULL;
    ASSERT_TRUE(tangine_graph_run(g,ctx,NULL,&rr)==TANGINE_ERR_BUILDER);
    ASSERT_TRUE(!calls && !fired && !rr);
    tangine_rule_attacks(b,a);
    tangine_rule_attacks(b,b);
    ASSERT_TRUE(tangine_graph_run(g,ctx,NULL,&rr)==TANGINE_ERR_CYCLE);
    ASSERT_TRUE(!calls && !fired && !rr);
    tangine_eval_option opt={.method=TANGINE_RECURSIVE};
    ASSERT_TRUE(tangine_graph_run(g,ctx,&opt,&rr)==TANGINE_OK);
    ASSERT_TRUE(calls==1 && fired && rr);
    tangine_run_result_destroy(rr);
    tangine_graph_destroy(g);
    tangine_graph_destroy(child);
    tangine_graph_destroy(leaf);
    tangine_map_context_destroy(ctx);
}

void test_run_compose(void) {
    test_invalid_descendant();
    test_run_compose_basic();
    test_run_compose_verdict_isolation();
    test_run_compose_handler_then_sub();
    test_run_cycle_detection();
    test_run_nil_subgraph();
}
