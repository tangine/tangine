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

    toulmin_graph_rule_verdict(g, test_score, &high);
    toulmin_eval_result *r = NULL;
    toulmin_eval_option opt = {.trace = true};
    ASSERT_TRUE(!toulmin_graph_evaluate(g, ctx, &opt, &r));
    toulmin_eval_result_destroy(r);
    toulmin_value *old = toulmin_value_retain(field(ctx->get(ctx, "judgments"), "case"));
    ASSERT_TRUE(toulmin_value_as_float(field(old, "verdict")) == high);
    toulmin_value *rows = field(old, "results");
    ASSERT_TRUE(toulmin_value_len(rows) == 1);
    toulmin_value *first = toulmin_value_list_at(rows, 0);
    ASSERT_TRUE(toulmin_value_as_float(field(first, "verdict")) == high);

    high = 2;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &r) == TOULMIN_ERR_RULE);
    ASSERT_TRUE(field(ctx->get(ctx, "judgments"), "case") == old);
    high = low = -1;
    ASSERT_TRUE(!toulmin_graph_evaluate(g, ctx, NULL, &r));
    toulmin_eval_result_destroy(r);
    toulmin_graph_destroy(g);
    toulmin_value *empty = field(ctx->get(ctx, "judgments"), "case");
    ASSERT_TRUE(toulmin_value_as_float(field(empty, "verdict")) == -1);
    ASSERT_TRUE(toulmin_value_len(field(empty, "results")) == 1);
    g = toulmin_graph_create("next");
    toulmin_graph_set_evidence_destructor(g,toulmin_value_release);
    toulmin_graph_rule_verdict(g,test_score,&low);
    ASSERT_TRUE(!toulmin_graph_evaluate(g, ctx, NULL, &r));
    ctx->set(ctx, "judgments", NULL);
    ASSERT_TRUE(toulmin_value_len(ctx->get(ctx, "judgments")) == 2);
    ASSERT_TRUE(field(ctx->get(ctx, "judgments"), "case") == empty);
    toulmin_eval_result_destroy(r);
    toulmin_graph_destroy(g);
    toulmin_map_context_destroy(ctx);
    ASSERT_TRUE(!strcmp(toulmin_value_as_string(field(first, "evidence"), NULL), "fact"));
    toulmin_value *trace = toulmin_value_list_at(field(first, "trace"), 0);
    ASSERT_TRUE(!strcmp(toulmin_value_as_string(field(trace, "role"), NULL), "rule"));
    ASSERT_TRUE(!strcmp(toulmin_value_as_string(field(trace, "evidence"), NULL), "fact"));
    toulmin_value_release(old);
}

void test_tick(void) {
    toulmin_context *ctx=toulmin_map_context_create();
    toulmin_graph *g=toulmin_graph_create("g"),*stop=toulmin_graph_create("s");
    toulmin_graph_set_evidence_destructor(g,toulmin_value_release);
    toulmin_graph_set_evidence_destructor(stop,toulmin_value_release);
    double zero=0,x=1,out=0;
    toulmin_rule *claim=toulmin_graph_rule_verdict(g,test_score,&zero);
    toulmin_rule *in=toulmin_graph_counter_verdict(g,test_score,&x);
    toulmin_graph_rule_verdict(stop,test_score,&zero);
    ASSERT_TRUE(!toulmin_rule_attacks_with_force(in,claim,.5));
    ASSERT_TRUE(toulmin_rule_weaken(in,claim,1,.5,.6));
    ASSERT_TRUE(!toulmin_rule_weaken(in,claim,1,.5,0));
    ASSERT_TRUE(toulmin_rule_strengthen(in,claim,.2,0,1));
    toulmin_tick_case regular={g,{.trace=true}},end={stop,{.retention=1.2}};
    ASSERT_TRUE(toulmin_tick(ctx,&regular,1,&end,1,&out));
    ASSERT_TRUE(!ctx->get(ctx,"judgments"));
    end.options.retention=0;
    const double rows[][3]={{1,-1./3,0},{1,0,.25},{0,0,.375},{1,-.375/1.375,.0625}};
    for(size_t i=0;i<4;i++){
        x=rows[i][0];
        ASSERT_TRUE(!toulmin_tick(ctx,&regular,1,&end,1,&out));
        toulmin_value *record=field(ctx->get(ctx,"judgments"),"g");
        ASSERT_NEAR(toulmin_value_as_float(field(record,"verdict")),rows[i][1],1e-12);
        toulmin_value *edges=field(field(record,"tick_trace"),"edges");
        ASSERT_NEAR(toulmin_value_as_float(field(toulmin_value_list_at(edges,0),"next")),rows[i][2],1e-12);
    }
    toulmin_eval_result *res=NULL;
    ASSERT_TRUE(!toulmin_graph_evaluate(g,ctx,NULL,&res));
    ASSERT_NEAR(res->verdict,-1./3,1e-12);
    toulmin_eval_result_destroy(res);
    toulmin_graph_destroy(g);
    toulmin_graph_destroy(stop);
    toulmin_map_context_destroy(ctx);
}

void test_tick_exception(void) {
    toulmin_context *ctx=toulmin_map_context_create();
    toulmin_graph *g=toulmin_graph_create("exception"),*stop=toulmin_graph_create("stop");
    toulmin_graph_set_evidence_destructor(g,toulmin_value_release);
    toulmin_graph_set_evidence_destructor(stop,toulmin_value_release);
    double x=1,y=1,z=1,out=0;
    toulmin_rule *claim=toulmin_graph_rule_verdict(g,test_score,&x);
    toulmin_rule *in=toulmin_graph_except_verdict(g,test_score,&y);
    toulmin_rule *other=toulmin_graph_except_verdict(g,test_score,&z);
    toulmin_graph_rule_verdict(stop,test_score,&x);
    ASSERT_TRUE(!toulmin_rule_attacks(in,claim));
    ASSERT_TRUE(!toulmin_rule_attacks(other,claim));
    ASSERT_TRUE(toulmin_rule_strengthen(in,claim,1,0,2.01));
    ASSERT_TRUE(!toulmin_rule_strengthen(in,claim,1,0,2));
    ASSERT_TRUE(!toulmin_rule_strengthen(other,claim,1,0,2));
    toulmin_tick_case regular={g,{.trace=true}},end={stop,{0}};
    for(int i=0;i<3;i++){
        ASSERT_TRUE(!toulmin_tick(ctx,&regular,1,&end,1,&out));
        toulmin_value *record=field(ctx->get(ctx,"judgments"),"exception");
        ASSERT_NEAR(toulmin_value_as_float(field(record,"verdict")),-1,1e-12);
        toulmin_value *edges=field(field(record,"tick_trace"),"edges");
        ASSERT_NEAR(toulmin_value_as_float(field(toulmin_value_list_at(edges,0),"next")),2,1e-12);
    }
    toulmin_graph_destroy(g); toulmin_graph_destroy(stop);
    toulmin_map_context_destroy(ctx);
}
