#include "test.h"
#include <toulmin/toulmin.h>
#include <string.h>

static int calls, released;
static void release(void *ev) {
    ASSERT_TRUE(ev == &calls);
    released++;
}

static toulmin_status score(toulmin_context *c, toulmin_spec *const *s, size_t n,
                            void *ud, double *v, void **ev) {
    (void)s; (void)n; (void)ud;
    ASSERT_TRUE(c->get(c, "parent") == &calls && !c->get(c, "seen"));
    c->set(c, "seen", &calls);
    *v = toulmin_value_as_float(c->get(c, "x"));
    *ev = &calls;
    calls++;
    return TOULMIN_OK;
}

void test_quantify(void) {
    toulmin_graph *g = toulmin_graph_create("quantify");
    toulmin_graph_set_evidence_destructor(g, release);
    toulmin_rule *a = toulmin_rule_all(toulmin_graph_rule_verdict(g, score, NULL), "xs", "x");
    toulmin_rule *b = toulmin_rule_any(toulmin_graph_rule_verdict(g, score, NULL), "xs", "x");
    ASSERT_TRUE(a && b && strcmp(toulmin_rule_id(a), toulmin_rule_id(b)));
    toulmin_context *c = toulmin_map_context_create();
    c->set(c, "parent", &calls);
    toulmin_results *r = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, c, NULL, &r) == TOULMIN_ERR_RULE);
    toulmin_value *xs = toulmin_value_list();
    c->set(c, "xs", xs);
    ASSERT_TRUE(!toulmin_graph_evaluate(g, c, NULL, &r));
    size_t n;
    const toulmin_eval_result *it = toulmin_results_items(r, &n);
    ASSERT_TRUE(n == 1 && it[0].verdict == 1);
    toulmin_results_destroy(r);
    toulmin_value_list_append(xs, toulmin_value_float(-0.5));
    toulmin_value_list_append(xs, toulmin_value_float(0.75));
    toulmin_eval_option opt = {.trace = true};
    ASSERT_TRUE(!toulmin_graph_evaluate(g, c, &opt, &r));
    it = toulmin_results_items(r, &n);
    ASSERT_TRUE(n == 2 && it[0].verdict == -0.5 && it[1].verdict == 0.75);
    const toulmin_eval_result *rows = toulmin_results_items(it[0].evidence, &n);
    ASSERT_TRUE(n == 2 && !strcmp(rows[1].name, "xs[1]") && rows[0].applicability == 0.25);
    ASSERT_TRUE(calls == 4 && !c->get(c, "seen") && !c->get(c, "x"));
    toulmin_results_destroy(r);
    ASSERT_TRUE(released == 1);
    toulmin_value_list_append(xs, toulmin_value_float(2));
    ASSERT_TRUE(toulmin_graph_evaluate(g, c, NULL, &r) == TOULMIN_ERR_RULE);
    ASSERT_TRUE(released == 2 && strstr(toulmin_graph_last_error(g), "xs[2]"));
    toulmin_rule_any(a, "xs", "x");
    ASSERT_TRUE(toulmin_graph_evaluate(g, c, NULL, &r) == TOULMIN_ERR_BUILDER);
    toulmin_map_context_destroy(c);
    toulmin_value_release(xs);
    toulmin_graph_destroy(g);
}
