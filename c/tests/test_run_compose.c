#include "test.h"

#include <toulmin/toulmin.h>

#include <stdbool.h>
#include <stdlib.h>

static toulmin_status pw_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TOULMIN_OK; }
static toulmin_status sub_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TOULMIN_OK; }
static toulmin_status g1_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TOULMIN_OK; }
static toulmin_status g2_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; *act = true; *ev = NULL; return TOULMIN_OK; }

static toulmin_status mark_ran(const toulmin_trace_entry *self, const toulmin_trace *t, void *ud)
{ (void)self; (void)t; *(bool *)ud = true; return TOULMIN_OK; }

/* ctx가 아래로 흐르는지 확인: 기대 ctx와 toulmin_trace_ctx(t)가 같은 포인터여야 한다. */
static toulmin_context *g_expected_ctx = NULL;
static bool        g_ctx_ok = false;
static toulmin_status check_ctx(const toulmin_trace_entry *self, const toulmin_trace *t, void *ud)
{ (void)self; (void)ud; g_ctx_ok = (toulmin_trace_ctx(t) == g_expected_ctx); return TOULMIN_OK; }

/* 발화 순서 기록: 핸들러 먼저(1) → 하위 그래프 나중(2). */
static int g_seq = 0;
static int g_parent_seq = 0, g_sub_seq = 0;
static toulmin_status rec_parent(const toulmin_trace_entry *self, const toulmin_trace *t, void *ud)
{ (void)self; (void)t; (void)ud; g_parent_seq = ++g_seq; return TOULMIN_OK; }
static toulmin_status rec_sub(const toulmin_trace_entry *self, const toulmin_trace *t, void *ud)
{ (void)self; (void)t; (void)ud; g_sub_seq = ++g_seq; return TOULMIN_OK; }

/* 부모 w Active → toulmin_rule_run(w, sub) → sub의 핸들러 발화 + ctx 아래로 전달. */
static void test_run_compose_basic(void) {
    toulmin_context *ctx = toulmin_map_context_create();
    g_expected_ctx = ctx;
    g_ctx_ok = false;

    toulmin_graph *sub = toulmin_graph_create("sub");
    bool sub_ran = false;
    toulmin_rule *sr = toulmin_graph_rule(sub, sub_fn, NULL);
    toulmin_rule_run_on(sr, mark_ran, &sub_ran);
    /* 두 번째 핸들러로 ctx 흐름 확인 (같은 노드에 하나만 → 별 규칙 필요) */

    toulmin_graph *g = toulmin_graph_create("g");
    toulmin_rule *w = toulmin_graph_rule(g, pw_fn, NULL);
    toulmin_rule_run_on(w, check_ctx, NULL);   /* 부모 노드에서 ctx 확인 */
    toulmin_rule_run(w, sub);

    toulmin_run_result *rr = NULL;
    ASSERT_TRUE(toulmin_graph_run(g, ctx, NULL, &rr) == TOULMIN_OK);
    ASSERT_TRUE(sub_ran);                 /* 하위 그래프 핸들러 발화 */
    ASSERT_TRUE(g_ctx_ok);                /* ctx가 그대로 흐름 */

    toulmin_run_result_destroy(rr);
    toulmin_graph_destroy(g);
    toulmin_graph_destroy(sub);                /* 하위는 차용 — 개별 해제 */
    toulmin_map_context_destroy(ctx);
}

/* 하위 그래프가 Run되어도 부모 results의 verdict는 1.0 그대로(격리). */
static void test_run_compose_verdict_isolation(void) {
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_graph *sub = toulmin_graph_create("sub");
    bool sub_ran = false;
    toulmin_rule_run_on(toulmin_graph_rule(sub, sub_fn, NULL), mark_ran, &sub_ran);

    toulmin_graph *g = toulmin_graph_create("g");
    toulmin_rule *w = toulmin_graph_rule(g, pw_fn, NULL);
    toulmin_rule_run(w, sub);

    toulmin_run_result *rr = NULL;
    ASSERT_TRUE(toulmin_graph_run(g, ctx, NULL, &rr) == TOULMIN_OK);
    size_t n; const toulmin_eval_result *items = toulmin_results_items(toulmin_run_result_results(rr), &n);
    ASSERT_TRUE(n == 1);                   /* 부모 워런트 1건 — 하위 결과는 안 샘 */
    if (n == 1) ASSERT_NEAR(items[0].verdict, 1.0, 1e-9);
    ASSERT_TRUE(sub_ran);

    toulmin_run_result_destroy(rr);
    toulmin_graph_destroy(g);
    toulmin_graph_destroy(sub);
    toulmin_map_context_destroy(ctx);
}

/* 핸들러 먼저, 하위 그래프 나중 (노드당 (a) run_on → (b) run_graph). */
static void test_run_compose_handler_then_sub(void) {
    toulmin_context *ctx = toulmin_map_context_create();
    g_seq = 0; g_parent_seq = 0; g_sub_seq = 0;

    toulmin_graph *sub = toulmin_graph_create("sub");
    toulmin_rule_run_on(toulmin_graph_rule(sub, sub_fn, NULL), rec_sub, NULL);

    toulmin_graph *g = toulmin_graph_create("g");
    toulmin_rule *w = toulmin_graph_rule(g, pw_fn, NULL);
    toulmin_rule_run_on(w, rec_parent, NULL);
    toulmin_rule_run(w, sub);

    toulmin_run_result *rr = NULL;
    ASSERT_TRUE(toulmin_graph_run(g, ctx, NULL, &rr) == TOULMIN_OK);
    ASSERT_TRUE(g_parent_seq == 1);       /* 핸들러 먼저 */
    ASSERT_TRUE(g_sub_seq == 2);          /* 하위 그래프 나중 */

    toulmin_run_result_destroy(rr);
    toulmin_graph_destroy(g);
    toulmin_graph_destroy(sub);
    toulmin_map_context_destroy(ctx);
}

/* g1 노드 →run→ g2, g2 노드 →run→ g1 → TOULMIN_ERR_RUN_CYCLE. */
static void test_run_cycle_detection(void) {
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_graph *g1 = toulmin_graph_create("g1");
    toulmin_graph *g2 = toulmin_graph_create("g2");
    toulmin_rule_run(toulmin_graph_rule(g1, g1_fn, NULL), g2);
    toulmin_rule_run(toulmin_graph_rule(g2, g2_fn, NULL), g1);

    toulmin_run_result *rr = NULL;
    ASSERT_TRUE(toulmin_graph_run(g1, ctx, NULL, &rr) == TOULMIN_ERR_RUN_CYCLE);
    ASSERT_NULL(rr);                      /* 디스패치 이전 실패 → *out NULL */
    ASSERT_TRUE(strstr(toulmin_graph_last_error(g1), "run cycle") != NULL);

    toulmin_graph_destroy(g1);
    toulmin_graph_destroy(g2);
    toulmin_map_context_destroy(ctx);
}

/* toulmin_rule_run(w, NULL) → 지연 빌더 오류 → toulmin_graph_run은 TOULMIN_ERR_BUILDER. */
static void test_run_nil_subgraph(void) {
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_graph *g = toulmin_graph_create("g");
    toulmin_rule *w = toulmin_graph_rule(g, pw_fn, NULL);
    toulmin_rule_run(w, NULL);                 /* 지연 오류 */

    toulmin_run_result *rr = NULL;
    ASSERT_TRUE(toulmin_graph_run(g, ctx, NULL, &rr) == TOULMIN_ERR_BUILDER);
    ASSERT_NULL(rr);

    toulmin_graph_destroy(g);
    toulmin_map_context_destroy(ctx);
}

static toulmin_status counted(toulmin_context *c,toulmin_spec *const *s,size_t n,void *ud,bool *act,void **ev) {
    (void)c;(void)s;(void)n;
    ++*(int *)ud;
    *act=true;
    *ev=NULL;
    return TOULMIN_OK;
}

static void test_invalid_descendant(void) {
    int calls=0;
    bool fired=false;
    toulmin_graph *g=toulmin_graph_create("parent"), *child=toulmin_graph_create("child"), *leaf=toulmin_graph_create("leaf");
    toulmin_context *ctx=toulmin_map_context_create();
    toulmin_rule *root=toulmin_graph_rule(g,counted,&calls);
    toulmin_rule_run_on(root,mark_ran,&fired);
    toulmin_rule_run(root,child);
    toulmin_rule_run(toulmin_graph_rule(child,sub_fn,NULL),leaf);
    toulmin_rule *a=toulmin_graph_rule(leaf,g1_fn,NULL);
    toulmin_rule *b=toulmin_graph_rule(leaf,g2_fn,NULL);
    toulmin_run_result *rr=NULL;
    ASSERT_TRUE(toulmin_graph_run(g,ctx,NULL,&rr)==TOULMIN_ERR_BUILDER);
    ASSERT_TRUE(!calls && !fired && !rr);
    toulmin_rule_attacks(b,a);
    toulmin_rule_attacks(b,b);
    ASSERT_TRUE(toulmin_graph_run(g,ctx,NULL,&rr)==TOULMIN_ERR_CYCLE);
    ASSERT_TRUE(!calls && !fired && !rr);
    toulmin_eval_option opt={.method=TOULMIN_RECURSIVE};
    ASSERT_TRUE(toulmin_graph_run(g,ctx,&opt,&rr)==TOULMIN_OK);
    ASSERT_TRUE(calls==1 && fired && rr);
    toulmin_run_result_destroy(rr);
    toulmin_graph_destroy(g);
    toulmin_graph_destroy(child);
    toulmin_graph_destroy(leaf);
    toulmin_map_context_destroy(ctx);
}

void test_run_compose(void) {
    test_invalid_descendant();
    test_run_compose_basic();
    test_run_compose_verdict_isolation();
    test_run_compose_handler_then_sub();
    test_run_cycle_detection();
    test_run_nil_subgraph();
}
