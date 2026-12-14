#include <toulmin/toulmin.h>
#include "test.h"
#include <string.h>

static toulmin_value *field(toulmin_value *m, const char *name) {
    toulmin_value *v = NULL;
    ASSERT_TRUE(toulmin_value_map_get(m, name, &v));
    return v;
}

static toulmin_status test_score(toulmin_context *ctx, toulmin_spec *const *s, size_t n,
                                 void *data, double *v, void **ev) {
    (void)ctx; (void)s; (void)n;
    *v = *(double *)data;
    *ev = toulmin_value_string("fact");
    return TOULMIN_OK;
}

void test_judgments(void) {
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_graph *g = toulmin_graph_create("case");
    toulmin_graph_set_evidence_destructor(g, toulmin_value_release);
    double low = 0.5, high = 0.75;
    toulmin_graph_rule_verdict(g, test_score, &low);
    toulmin_graph_rule_verdict(g, test_score, &high);
    toulmin_results *r = NULL;
    toulmin_eval_option opt = {.trace = true};
    ASSERT_TRUE(!toulmin_graph_evaluate(g, ctx, &opt, &r));
    toulmin_results_destroy(r);
    toulmin_value *old = toulmin_value_retain(field(ctx->get(ctx, "judgments"), "case"));
    ASSERT_TRUE(toulmin_value_as_float(field(old, "verdict")) == high);
    toulmin_value *rows = field(old, "results");
    ASSERT_TRUE(toulmin_value_len(rows) == 2);
    toulmin_value *first = toulmin_value_list_at(rows, 0);
    ASSERT_TRUE(toulmin_value_as_float(field(first, "verdict")) == low);
    ASSERT_TRUE(toulmin_value_as_float(field(toulmin_value_list_at(rows, 1), "verdict")) == high);
    high = 2;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &r) == TOULMIN_ERR_RULE);
    ASSERT_TRUE(field(ctx->get(ctx, "judgments"), "case") == old);
    high = low = -1;
    ASSERT_TRUE(!toulmin_graph_evaluate(g, ctx, NULL, &r));
    toulmin_results_destroy(r);
    toulmin_graph_destroy(g);
    toulmin_value *empty = field(ctx->get(ctx, "judgments"), "case");
    ASSERT_TRUE(toulmin_value_as_float(field(empty, "verdict")) == -1);
    ASSERT_TRUE(toulmin_value_len(field(empty, "results")) == 0);
    g = toulmin_graph_create("next");
    ASSERT_TRUE(!toulmin_graph_evaluate(g, ctx, NULL, &r));
    ctx->set(ctx, "judgments", NULL);
    ASSERT_TRUE(toulmin_value_len(ctx->get(ctx, "judgments")) == 2);
    ASSERT_TRUE(field(ctx->get(ctx, "judgments"), "case") == empty);
    toulmin_results_destroy(r);
    toulmin_graph_destroy(g);
    toulmin_map_context_destroy(ctx);
    ASSERT_TRUE(!strcmp(toulmin_value_as_string(field(first, "evidence"), NULL), "fact"));
    toulmin_value *trace = toulmin_value_list_at(field(first, "trace"), 0);
    ASSERT_TRUE(!strcmp(toulmin_value_as_string(field(trace, "role"), NULL), "rule"));
    ASSERT_TRUE(!strcmp(toulmin_value_as_string(field(trace, "evidence"), NULL), "fact"));
    toulmin_value_release(old);
}
