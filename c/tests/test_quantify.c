#include "test.h"
#include <tangine/tangine.h>
#include <string.h>

static int calls, released;
static void release(void *ev) {
    ASSERT_TRUE(ev == &calls);
    released++;
}

static tangine_status score(tangine_context *c, tangine_spec *const *s, size_t n,
                            void *ud, double *v, void **ev) {
    (void)s; (void)n; (void)ud;
    ASSERT_TRUE(c->get(c, "parent") == &calls && !c->get(c, "seen"));
    c->set(c, "seen", &calls);
    *v = tangine_value_as_float(c->get(c, "x"));
    *ev = &calls;
    calls++;
    return TANGINE_OK;
}

void test_quantify(void) {
    tangine_graph *g = tangine_graph_create("quantify");
    tangine_graph_set_evidence_destructor(g, release);
    tangine_rule *a = tangine_rule_all(tangine_graph_rule_verdict(g, score, NULL), "xs", "x");
    tangine_rule *b = tangine_rule_any(tangine_graph_rule_verdict(g, score, NULL), "xs", "x");
    tangine_rule_attacks_with_force(b,a,0);
    ASSERT_TRUE(a && b && strcmp(tangine_rule_id(a), tangine_rule_id(b)));
    tangine_context *c = tangine_map_context_create();
    c->set(c, "parent", &calls);
    tangine_eval_result *r = NULL;
    ASSERT_TRUE(tangine_graph_evaluate(g, c, NULL, &r) == TANGINE_ERR_RULE);
    tangine_value *xs = tangine_value_list();
    c->set(c, "xs", xs);
    ASSERT_TRUE(!tangine_graph_evaluate(g, c, NULL, &r));
    size_t n;
    ASSERT_TRUE(r && r->verdict == 1);
    tangine_eval_result_destroy(r);
    tangine_value_list_append(xs, tangine_value_float(-0.5));
    tangine_value_list_append(xs, tangine_value_float(0.75));
    tangine_eval_option opt = {.trace = true};
    ASSERT_TRUE(!tangine_graph_evaluate(g, c, &opt, &r));
    ASSERT_TRUE(r && r->verdict == -0.5 && r->trace[1].verdict == 0.75);
    const tangine_eval_result *rows = tangine_results_items(r->evidence, &n);
    ASSERT_TRUE(n == 2 && !strcmp(rows[1].name, "xs[1]") && rows[0].applicability == 0.25);
    ASSERT_TRUE(calls == 4 && !c->get(c, "seen") && !c->get(c, "x"));
    tangine_eval_result_destroy(r);
    ASSERT_TRUE(released == 1);
    tangine_value_list_append(xs, tangine_value_float(2));
    ASSERT_TRUE(tangine_graph_evaluate(g, c, NULL, &r) == TANGINE_ERR_RULE);
    ASSERT_TRUE(released == 2 && strstr(tangine_graph_last_error(g), "xs[2]"));
    tangine_rule_any(a, "xs", "x");
    ASSERT_TRUE(tangine_graph_evaluate(g, c, NULL, &r) == TANGINE_ERR_BUILDER);
    tangine_map_context_destroy(c);
    tangine_value_release(xs);
    tangine_graph_destroy(g);
}
