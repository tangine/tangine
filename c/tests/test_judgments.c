#include <tangine/tangine.h>
#include "test.h"
#include <string.h>

static tangine_value *field(tangine_value *m, const char *name) {
    tangine_value *v = NULL;
    ASSERT_TRUE(tangine_value_map_get(m, name, &v));
    return v;
}

static tangine_status test_score(tangine_context *ctx, tangine_spec *const *s, size_t n,
                                 void *data, double *v, void **ev) {
    (void)ctx; (void)s; (void)n;
    *v = *(double *)data;
    *ev = tangine_value_string("fact");
    return TANGINE_OK;
}

void test_judgments(void) {
    tangine_context *ctx = tangine_map_context_create();
    tangine_graph *g = tangine_graph_create("case");
    tangine_graph_set_evidence_destructor(g, tangine_value_release);
    double low = 0.5, high = 0.75;

    tangine_graph_rule_verdict(g, test_score, &high);
    tangine_eval_result *r = NULL;
    tangine_eval_option opt = {.trace = true};
    ASSERT_TRUE(!tangine_graph_evaluate(g, ctx, &opt, &r));
    tangine_eval_result_destroy(r);
    tangine_value *old = tangine_value_retain(field(ctx->get(ctx, "judgments"), "case"));
    ASSERT_TRUE(tangine_value_as_float(field(old, "verdict")) == high);
    tangine_value *rows = field(old, "results");
    ASSERT_TRUE(tangine_value_len(rows) == 1);
    tangine_value *first = tangine_value_list_at(rows, 0);
    ASSERT_TRUE(tangine_value_as_float(field(first, "verdict")) == high);

    high = 2;
    ASSERT_TRUE(tangine_graph_evaluate(g, ctx, NULL, &r) == TANGINE_ERR_RULE);
    ASSERT_TRUE(field(ctx->get(ctx, "judgments"), "case") == old);
    high = low = -1;
    ASSERT_TRUE(!tangine_graph_evaluate(g, ctx, NULL, &r));
    tangine_eval_result_destroy(r);
    tangine_graph_destroy(g);
    tangine_value *empty = field(ctx->get(ctx, "judgments"), "case");
    ASSERT_TRUE(tangine_value_as_float(field(empty, "verdict")) == -1);
    ASSERT_TRUE(tangine_value_len(field(empty, "results")) == 1);
    g = tangine_graph_create("next");
    tangine_graph_set_evidence_destructor(g,tangine_value_release);
    tangine_graph_rule_verdict(g,test_score,&low);
    ASSERT_TRUE(!tangine_graph_evaluate(g, ctx, NULL, &r));
    ctx->set(ctx, "judgments", NULL);
    ASSERT_TRUE(tangine_value_len(ctx->get(ctx, "judgments")) == 2);
    ASSERT_TRUE(field(ctx->get(ctx, "judgments"), "case") == empty);
    tangine_eval_result_destroy(r);
    tangine_graph_destroy(g);
    tangine_map_context_destroy(ctx);
    ASSERT_TRUE(!strcmp(tangine_value_as_string(field(first, "evidence"), NULL), "fact"));
    tangine_value *trace = tangine_value_list_at(field(first, "trace"), 0);
    ASSERT_TRUE(!strcmp(tangine_value_as_string(field(trace, "role"), NULL), "rule"));
    ASSERT_TRUE(!strcmp(tangine_value_as_string(field(trace, "evidence"), NULL), "fact"));
    tangine_value_release(old);
}
