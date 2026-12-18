#include "test.h"

#include <toulmin/toulmin.h>

#include <math.h>
#include <stdlib.h>

/* 0.2.0 의미론: verdict 규칙, bool 호환, 예외 게이트·applicability, 공격 강도, Qualifier NaN.
   (Go graph_evaluate_*_test.go, attack_force_test.go, test_qualifier_panic_nan_test.go 대응) */

/* --- 규칙 함수 ---
   정체성 키는 (fn, user_data)이므로 같은 함수를 user_data만 달리해 여러 규칙으로 쓴다. */

/* bool 규칙: user_data = const bool * */
static toulmin_status vb_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, bool *act, void **ev)
{ (void)c; (void)s; (void)n; *act = *(const bool *)ud; *ev = NULL; return TOULMIN_OK; }

/* verdict 규칙: user_data = const double * */
static toulmin_status vv_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, double *v, void **ev)
{ (void)c; (void)s; (void)n; *v = *(const double *)ud; *ev = NULL; return TOULMIN_OK; }

/* 호출되면 표시하는 verdict 규칙: user_data = struct probe * */
struct probe { double v; int calls; };
static toulmin_status probe_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, double *v, void **ev)
{
    (void)c; (void)s; (void)n;
    struct probe *p = ud;
    p->calls++;
    *v = p->v;
    *ev = NULL;
    return TOULMIN_OK;
}

/* evidence를 할당해 내는 verdict 규칙: user_data = const double * */
static toulmin_status vev_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, double *v, void **ev)
{
    (void)c; (void)s; (void)n;
    *v = *(const double *)ud;
    *ev = malloc(8);
    return TOULMIN_OK;
}
static int dtor_calls = 0;
static void count_free(void *p) { dtor_calls++; free(p); }

/* 실패 상태를 내는 verdict 규칙 */
static toulmin_status vfail_fn(toulmin_context *c, toulmin_spec *const *s, size_t n, void *ud, double *v, void **ev)
{ (void)c; (void)s; (void)n; (void)ud; (void)v; *ev = NULL; return TOULMIN_ERR_RULE; }

/* --- 공용 헬퍼 --- */

/* 호출자가 결론을 해제한다. */
static const toulmin_eval_result *eval_claim(toulmin_graph *g, bool trace, toulmin_eval_result **res_out) {
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_eval_option opt = { TOULMIN_MATRIX, trace, false, 0, 0, 0 };
    *res_out = NULL;
    toulmin_status st = toulmin_graph_evaluate(g, ctx, &opt, res_out);
    toulmin_map_context_destroy(ctx);
    TOULMIN_CHECK(st == TOULMIN_OK, "evaluate TOULMIN_OK");
    if (st != TOULMIN_OK) return NULL;
    return *res_out;
}

/* --- bool 호환: bool 규칙과 ±1 verdict 규칙이 정확히 같다 --- */

static const bool B_T = true;

/* w(q0.8) ← c1(q0.7), c2(q0.4, 비활성), c3(q0.3); c1 ← c4(q0.9) */
static toulmin_graph *build_compat(bool use_bool, const void *ud[5]) {
    toulmin_graph *g = toulmin_graph_create("compat");
    toulmin_rule *r[5];
    for (int i = 0; i < 5; i++) {
        if (i == 0)
            r[i] = use_bool ? toulmin_graph_rule(g, vb_fn, (void *)ud[i])
                            : toulmin_graph_rule_verdict(g, vv_fn, (void *)ud[i]);
        else
            r[i] = use_bool ? toulmin_graph_counter(g, vb_fn, (void *)ud[i])
                            : toulmin_graph_counter_verdict(g, vv_fn, (void *)ud[i]);
    }
    toulmin_rule_qualifier(r[0], 0.8);
    toulmin_rule_qualifier(r[1], 0.7);
    toulmin_rule_qualifier(r[2], 0.4);
    toulmin_rule_qualifier(r[3], 0.3);
    toulmin_rule_qualifier(r[4], 0.9);
    toulmin_rule_attacks(r[1], r[0]);
    toulmin_rule_attacks(r[2], r[0]);
    toulmin_rule_attacks(r[3], r[0]);
    toulmin_rule_attacks(r[4], r[1]);
    return g;
}

static void test_bool_compat(void) {
    /* 별개 정체성을 위해 규칙마다 다른 주소의 user_data를 쓴다. */
    static const bool bt0 = true, bt1 = true, bf2 = false, bt3 = true, bt4 = true;
    static const double dp0 = 1.0, dp1 = 1.0, dm2 = -1.0, dp3 = 1.0, dp4 = 1.0;
    const void *bud[5] = { &bt0, &bt1, &bf2, &bt3, &bt4 };
    const void *dud[5] = { &dp0, &dp1, &dm2, &dp3, &dp4 };

    /* All three incoming verdicts are nonpositive. */
    double expected = 2 * 0.8 - 1;

    for (int t = 0; t < 2; t++) {
        toulmin_graph *gb = build_compat(true, bud);
        toulmin_graph *gf = build_compat(false, dud);
        toulmin_eval_result *rb = NULL, *rf = NULL;
        const toulmin_eval_result *ib = eval_claim(gb, t == 1, &rb);
        const toulmin_eval_result *iff = eval_claim(gf, t == 1, &rf);
        ASSERT_TRUE(ib && iff);
        if (ib && iff) {
            ASSERT_TRUE(ib->verdict == expected);    /* 비트 단위 동일 */
            ASSERT_TRUE(iff->verdict == expected);
            ASSERT_TRUE(ib->applicability == 1.0);
        }
        toulmin_eval_result_destroy(rb);
        toulmin_eval_result_destroy(rf);
        toulmin_graph_destroy(gb);
        toulmin_graph_destroy(gf);
    }
}

/* --- verdict 범위·NaN 오류 --- */

static void test_verdict_range(void) {
    static double bad[4];
    bad[0] = 1.5; bad[1] = -1.0001; bad[2] = NAN; bad[3] = INFINITY;
    for (int k = 0; k < 4; k++) {
        for (int t = 0; t < 2; t++) {
            toulmin_graph *g = toulmin_graph_create("range");
            toulmin_context *ctx = toulmin_map_context_create();
            ASSERT_NOT_NULL(toulmin_graph_rule_verdict(g, vv_fn, &bad[k]));
            toulmin_eval_option opt = { TOULMIN_MATRIX, t == 1, false, 0, 0, 0 };
            toulmin_eval_result *res = NULL;
            ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, &opt, &res) == TOULMIN_ERR_RULE);
            ASSERT_NULL(res);
            ASSERT_NOT_NULL(strstr(toulmin_graph_last_error(g), "out of range [-1, 1]"));
            ASSERT_NOT_NULL(strstr(toulmin_graph_last_error(g), "rule verdict"));

            toulmin_run_result *rr = NULL;
            ASSERT_TRUE(toulmin_graph_run(g, ctx, NULL, &rr) == TOULMIN_ERR_RULE);
            ASSERT_NULL(rr);
            toulmin_map_context_destroy(ctx);
            toulmin_graph_destroy(g);
        }
    }

    /* 공격자의 범위 오류도 전파된다. */
    {
        static const double one = 1.0, over = 2.0;
        toulmin_graph *g = toulmin_graph_create("range-attacker");
        toulmin_context *ctx = toulmin_map_context_create();
        toulmin_rule *w = toulmin_graph_rule_verdict(g, vv_fn, (void *)&one);
        toulmin_rule *c = toulmin_graph_counter_verdict(g, vv_fn, (void *)&over);
        toulmin_rule_attacks(c, w);
        toulmin_eval_result *res = NULL;
        ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_ERR_RULE);
        ASSERT_NULL(res);
        toulmin_map_context_destroy(ctx);
        toulmin_graph_destroy(g);
    }

    /* 경계값 ±1은 합법. */
    {
        static const double lo = -1.0, hi = 1.0;
        toulmin_graph *g = toulmin_graph_create("bounds");
        toulmin_rule *root=toulmin_graph_rule_verdict(g, vv_fn, (void *)&hi);
        toulmin_rule_attacks(toulmin_graph_counter_verdict(g,vv_fn,(void *)&lo),root);
        toulmin_eval_result *res = NULL;
        const toulmin_eval_result *it = eval_claim(g, false, &res);
        ASSERT_NOT_NULL(res);
        if (it) ASSERT_TRUE(it->verdict == 1.0);
        toulmin_eval_result_destroy(res);
        toulmin_graph_destroy(g);
    }

    /* 범위 오류 규칙이 낸 evidence는 dtor로 회수된다(누수 없음). */
    {
        static const double over = 3.0;
        toulmin_graph *g = toulmin_graph_create("range-ev");
        toulmin_context *ctx = toulmin_map_context_create();
        toulmin_graph_set_evidence_destructor(g, count_free);
        toulmin_graph_rule_verdict(g, vev_fn, (void *)&over);
        dtor_calls = 0;
        toulmin_eval_result *res = NULL;
        ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_ERR_RULE);
        ASSERT_TRUE(dtor_calls == 1);
        toulmin_map_context_destroy(ctx);
        toulmin_graph_destroy(g);
    }

    /* verdict 규칙의 실패 상태는 기존과 같은 "failed" 경로. */
    {
        toulmin_graph *g = toulmin_graph_create("vfail");
        toulmin_context *ctx = toulmin_map_context_create();
        toulmin_graph_rule_verdict(g, vfail_fn, NULL);
        toulmin_eval_result *res = NULL;
        ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_ERR_RULE);
        ASSERT_NOT_NULL(strstr(toulmin_graph_last_error(g), "failed"));
        toulmin_map_context_destroy(ctx);
        toulmin_graph_destroy(g);
    }
}

/* --- 부분 verdict, applicability, 지연 평가 --- */

static void test_partial_verdict(void) {
    /* v = 0은 '반쯤 해당'(해당 없음이 아님): a = 0.5 → verdict 0, 결과는 남는다. */
    {
        static const double zero = 0.0;
        toulmin_graph *g = toulmin_graph_create("half");
        toulmin_graph_rule_verdict(g, vv_fn, (void *)&zero);
        toulmin_eval_result *res = NULL;
        const toulmin_eval_result *it = eval_claim(g, false, &res);
        ASSERT_NOT_NULL(res);
        if (it) {
            ASSERT_TRUE(it->verdict == 0.0);
            ASSERT_TRUE(it->applicability == 0.5);
        }
        toulmin_eval_result_destroy(res);
        toulmin_graph_destroy(g);
    }
    /* v = 0.5 → a = 0.75; q = 0.8 → raw 0.6 → verdict 0.2 */
    {
        static const double half = 0.5;
        toulmin_graph *g = toulmin_graph_create("q");
        toulmin_rule_qualifier(toulmin_graph_rule_verdict(g, vv_fn, (void *)&half), 0.8);
        toulmin_eval_result *res = NULL;
        const toulmin_eval_result *it = eval_claim(g, false, &res);
        ASSERT_NOT_NULL(res);
        if (it) {
            ASSERT_NEAR(it->verdict, 0.2, 1e-12);
            ASSERT_TRUE(it->applicability == 0.75);
        }
        toulmin_eval_result_destroy(res);
        toulmin_graph_destroy(g);
    }
    /* v = -1이면 결과 없음 + 공격자 미평가(지연). */
    {
        static const double m1 = -1.0;
        struct probe p = { 1.0, 0 };
        toulmin_graph *g = toulmin_graph_create("lazy");
        toulmin_rule *w = toulmin_graph_rule_verdict(g, vv_fn, (void *)&m1);
        toulmin_rule *c = toulmin_graph_counter_verdict(g, probe_fn, &p);
        toulmin_rule_attacks(c, w);
        toulmin_eval_result *res = NULL;
        eval_claim(g, false, &res);
        ASSERT_TRUE(res && res->verdict==-1);
        ASSERT_TRUE(p.calls == 0);
        toulmin_eval_result_destroy(res);
        toulmin_graph_destroy(g);
    }
    /* v = -0.5는 Active: 공격자를 평가한다. a = 0.25 → verdict -0.5. */
    {
        static const double mh = -0.5;
        struct probe p = { -1.0, 0 };
        toulmin_graph *g = toulmin_graph_create("barely");
        toulmin_rule *w = toulmin_graph_rule_verdict(g, vv_fn, (void *)&mh);
        toulmin_rule *c = toulmin_graph_counter_verdict(g, probe_fn, &p);
        toulmin_rule_attacks(c, w);
        toulmin_eval_result *res = NULL;
        const toulmin_eval_result *it = eval_claim(g, false, &res);
        ASSERT_NOT_NULL(res);
        ASSERT_TRUE(p.calls == 1);
        if (it) {
            ASSERT_TRUE(it->verdict == -0.5);
            ASSERT_TRUE(it->applicability == 0.25);
        }
        toulmin_eval_result_destroy(res);
        toulmin_graph_destroy(g);
    }
}

/* --- 예외 게이트와 applicability --- */

static void test_except_gate(void) {
    struct gate_case {
        const char *name;
        double v;
        bool except;
        double verdict, applic;
    } cases[] = {
        { "three counters",         1.0, false, -0.5,                         1.0 },
        { "three full excepts",     1.0, true,  -1.0,                         0.0 },
        { "three partial excepts",  0.5, true,  2 * pow(0.5, 3) - 1,         pow(0.5, 3) },
        { "inactive excepts",      -1.0, true,   1.0,                         1.0 },
    };
    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        for (int t = 0; t < 2; t++) {
            double vs[3] = { cases[k].v, cases[k].v, cases[k].v };
            static const double one = 1.0;
            toulmin_graph *g = toulmin_graph_create("gate");
            toulmin_rule *w = toulmin_graph_rule_verdict(g, vv_fn, (void *)&one);
            for (int i = 0; i < 3; i++) {
                toulmin_rule *a = cases[k].except ? toulmin_graph_except_verdict(g, vv_fn, &vs[i])
                                             : toulmin_graph_counter_verdict(g, vv_fn, &vs[i]);
                toulmin_rule_attacks(a, w);
            }
            toulmin_eval_result *res = NULL;
            const toulmin_eval_result *it = eval_claim(g, t == 1, &res);
            ASSERT_NOT_NULL(res);
            if (it) {
                TOULMIN_CHECK(fabs(it->verdict - cases[k].verdict) < 1e-12, cases[k].name);
                TOULMIN_CHECK(fabs(it->applicability - cases[k].applic) < 1e-12, cases[k].name);
            }
            toulmin_eval_result_destroy(res);
            toulmin_graph_destroy(g);
        }
    }

    /* bool 예외도 같은 게이트: w ← c ← d(Except, 강도 0.5)
       → c 적용도 0.5 → c verdict 0 → w = 1. 강도 1이면 c가 -1로 게이트되어 w = 1. */
    for (int full = 0; full < 2; full++) {
        static const bool tw = true, tc = true, td = true;
        toulmin_graph *g = toulmin_graph_create("bool-except");
        toulmin_rule *w = toulmin_graph_rule(g, vb_fn, (void *)&tw);
        toulmin_rule *c = toulmin_graph_counter(g, vb_fn, (void *)&tc);
        toulmin_rule *d = toulmin_graph_except(g, vb_fn, (void *)&td);
        toulmin_rule_attacks(c, w);
        if (full) toulmin_rule_attacks(d, c);
        else      toulmin_rule_attacks_with_force(d, c, 0.5);
        toulmin_eval_result *res = NULL;
        const toulmin_eval_result *it = eval_claim(g, false, &res);
        ASSERT_NOT_NULL(res);
        if (it) {
            ASSERT_NEAR(it->verdict, 1.0, 1e-12);
            ASSERT_TRUE(it->applicability == 1.0);   /* w 자신은 예외에 맞지 않음 */
        }
        toulmin_eval_result_destroy(res);
        toulmin_graph_destroy(g);
    }
}

/* --- 공격 강도 --- */

static void test_attack_force(void) {
    struct force_case {
        const char *name;
        bool except;
        double force, verdict, applic;
    } cases[] = {
        { "counter F=0",    false, 0.0,  1.0,       1.0  },
        { "counter F=0.5",  false, 0.5,  1.0 / 3.0, 1.0  },   /* S = 0.5 → raw 2/3 */
        { "counter F=1",    false, 1.0,  0.0,       1.0  },
        { "except F=0",     true,  0.0,  1.0,       1.0  },
        { "except F=0.5",   true,  0.5,  0.0,       0.5  },   /* a_eff = 0.5 */
        { "except F=0.25",  true,  0.25, 0.5,       0.75 },
    };
    static const double one = 1.0, one_b = 1.0;
    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        for (int t = 0; t < 2; t++) {
            toulmin_graph *g = toulmin_graph_create("force");
            toulmin_rule *w = toulmin_graph_rule_verdict(g, vv_fn, (void *)&one);
            toulmin_rule *a = cases[k].except ? toulmin_graph_except_verdict(g, vv_fn, (void *)&one_b)
                                         : toulmin_graph_counter_verdict(g, vv_fn, (void *)&one_b);
            ASSERT_TRUE(toulmin_rule_attacks_with_force(a, w, cases[k].force) == TOULMIN_OK);
            toulmin_eval_result *res = NULL;
            const toulmin_eval_result *it = eval_claim(g, t == 1, &res);
            ASSERT_NOT_NULL(res);
            if (it) {
                TOULMIN_CHECK(fabs(it->verdict - cases[k].verdict) < 1e-12, cases[k].name);
                TOULMIN_CHECK(fabs(it->applicability - cases[k].applic) < 1e-12, cases[k].name);
            }
            toulmin_eval_result_destroy(res);
            toulmin_graph_destroy(g);
        }
    }

    /* 기본값: toulmin_rule_attacks == toulmin_rule_attacks_with_force(…, 1.0) (비트 단위). */
    {
        static const double half = 0.5;
        double got[2];
        for (int variant = 0; variant < 2; variant++) {
            toulmin_graph *g = toulmin_graph_create("default");
            toulmin_rule *w = toulmin_graph_rule_verdict(g, vv_fn, (void *)&one);
            toulmin_rule *c = toulmin_graph_counter_verdict(g, vv_fn, (void *)&half);
            toulmin_rule *d = toulmin_graph_except_verdict(g, vv_fn, (void *)&one_b);
            toulmin_rule_qualifier(d, 0.3);
            if (variant == 0) { toulmin_rule_attacks(c, w); toulmin_rule_attacks(d, w); }
            else { toulmin_rule_attacks_with_force(c, w, 1.0); toulmin_rule_attacks_with_force(d, w, 1.0); }
            toulmin_eval_result *res = NULL;
            const toulmin_eval_result *it = eval_claim(g, false, &res);
            got[variant] = it ? it->verdict : NAN;
            toulmin_eval_result_destroy(res);
            toulmin_graph_destroy(g);
        }
        ASSERT_TRUE(got[0] == got[1]);
        /* d is negative and c contributes .5. */
        ASSERT_NEAR(got[0], 1.0 / 3, 1e-12);
    }

    /* 검증: NaN·범위 밖 → TOULMIN_ERR_INVALID_ARG + 빌더 오류 래치, 간선 미추가. 경계 0·1은 합법. */
    {
        double bad[3] = { NAN, -0.1, 1.1 };
        for (int k = 0; k < 3; k++) {
            toulmin_graph *g = toulmin_graph_create("force-bad");
            toulmin_context *ctx = toulmin_map_context_create();
            toulmin_rule *w = toulmin_graph_rule_verdict(g, vv_fn, (void *)&one);
            toulmin_rule *c = toulmin_graph_counter_verdict(g, vv_fn, (void *)&one_b);
            ASSERT_TRUE(toulmin_rule_attacks_with_force(c, w, bad[k]) == TOULMIN_ERR_INVALID_ARG);
            ASSERT_NOT_NULL(strstr(toulmin_graph_last_error(g), "force must be between 0.0 and 1.0"));
            toulmin_eval_result *res = NULL;
            ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_ERR_BUILDER);
            ASSERT_NULL(res);
            toulmin_run_result *rr = NULL;
            ASSERT_TRUE(toulmin_graph_run(g, ctx, NULL, &rr) == TOULMIN_ERR_BUILDER);
            ASSERT_NULL(rr);
            toulmin_map_context_destroy(ctx);
            toulmin_graph_destroy(g);
        }
        toulmin_graph *g = toulmin_graph_create("force-ok");
        toulmin_graph *g2 = toulmin_graph_create("other");
        toulmin_rule *w = toulmin_graph_rule_verdict(g, vv_fn, (void *)&one);
        toulmin_rule *c = toulmin_graph_counter_verdict(g, vv_fn, (void *)&one_b);
        toulmin_rule *x = toulmin_graph_rule_verdict(g2, vv_fn, (void *)&one);
        ASSERT_TRUE(toulmin_rule_attacks_with_force(c, w, 0.0) == TOULMIN_OK);
        ASSERT_TRUE(toulmin_rule_attacks_with_force(c, w, 1.0) == TOULMIN_OK);
        ASSERT_TRUE(toulmin_rule_attacks_with_force(NULL, w, 0.5) == TOULMIN_ERR_INVALID_ARG);
        ASSERT_TRUE(toulmin_rule_attacks_with_force(c, NULL, 0.5) == TOULMIN_ERR_INVALID_ARG);
        ASSERT_TRUE(toulmin_rule_attacks_with_force(x, w, 0.5) == TOULMIN_ERR_INVALID_ARG);  /* 다른 graph */
        toulmin_eval_result *res = NULL;
        toulmin_context *ctx=toulmin_map_context_create();
        ASSERT_TRUE(toulmin_graph_evaluate(g,ctx,NULL,&res)==TOULMIN_ERR_BUILDER);
        toulmin_map_context_destroy(ctx);
        toulmin_graph_destroy(g);
        toulmin_graph_destroy(g2);
    }
}

/* --- Qualifier NaN --- */

static void test_qualifier_nan(void) {
    toulmin_graph *g = toulmin_graph_create("qnan");
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_rule *w = toulmin_graph_rule(g, vb_fn, (void *)&B_T);
    ASSERT_PTR_EQ(toulmin_rule_qualifier(w, NAN), w);   /* 체이닝 위해 self 반환 */
    ASSERT_NOT_NULL(strstr(toulmin_graph_last_error(g), "qualifier must be between 0.0 and 1.0"));
    toulmin_eval_result *res = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_ERR_BUILDER);
    ASSERT_NULL(res);
    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

/* --- trace의 rule_verdict, Run 경로 --- */

static int fired = 0;
static toulmin_status count_fire(const toulmin_trace_entry *self, const toulmin_trace *t, void *ud)
{ (void)self; (void)t; (void)ud; fired++; return TOULMIN_OK; }

static void test_trace_rule_verdict(void) {
    static const double half = 0.5, zero = 0.0, m1 = -1.0;
    /* Evaluate trace: w(v 0.5) ← c(v 0) — 엔트리마다 규칙 자신의 v. */
    {
        toulmin_graph *g = toulmin_graph_create("trace-v");
        toulmin_rule *w = toulmin_graph_rule_verdict(g, vv_fn, (void *)&half);
        toulmin_rule *c = toulmin_graph_counter_verdict(g, vv_fn, (void *)&zero);
        toulmin_rule_attacks(c, w);
        toulmin_eval_result *res = NULL;
        const toulmin_eval_result *it = eval_claim(g, true, &res);
        ASSERT_NOT_NULL(res);
        if (it) {
            ASSERT_TRUE(it->n_trace == 2);
            if (it->n_trace == 2) {
                ASSERT_TRUE(it->trace[0].rule_verdict == 0.5);
                ASSERT_TRUE(it->trace[0].activated);
                ASSERT_TRUE(it->trace[1].rule_verdict == 0.0);
                ASSERT_TRUE(it->trace[1].activated);   /* 0은 Active */
            }
            /* A zero counter has no effect. */
            ASSERT_NEAR(it->verdict, 0.5, 1e-12);
        }
        toulmin_eval_result_destroy(res);
        toulmin_graph_destroy(g);
    }
    /* Run trace: 전 노드 rule_verdict, Active(v > -1 && verdict > 0)만 발화. */
    {
        toulmin_graph *g = toulmin_graph_create("run-v");
        toulmin_rule *a = toulmin_graph_rule_verdict(g, vv_fn, (void *)&half);   /* verdict 0.5 → 발화 */
        toulmin_rule *b = toulmin_graph_rule_verdict(g, vv_fn, (void *)&zero);   /* verdict 0 → 미발화 */
        toulmin_rule *c = toulmin_graph_except_verdict(g, vv_fn, (void *)&m1);   /* 해당 없음 */
        toulmin_rule_attacks_with_force(b,a,0);
        toulmin_rule_attacks(c,a);
        toulmin_rule_run_on(a, count_fire, NULL);
        toulmin_rule_run_on(b, count_fire, NULL);
        toulmin_rule_run_on(c, count_fire, NULL);
        toulmin_context *ctx = toulmin_map_context_create();
        toulmin_run_result *rr = NULL;
        fired = 0;
        ASSERT_TRUE(toulmin_graph_run(g, ctx, NULL, &rr) == TOULMIN_OK);
        ASSERT_TRUE(fired == 1);
        size_t n = 0;
        const toulmin_trace_entry *all = toulmin_trace_all(toulmin_run_result_trace(rr), &n);
        ASSERT_TRUE(n == 3);
        if (n == 3) {
            ASSERT_TRUE(all[0].rule_verdict == 0.5);
            ASSERT_TRUE(all[1].rule_verdict == 0.0);
            ASSERT_TRUE(all[1].activated);
            ASSERT_TRUE(all[2].rule_verdict == -1.0);
            ASSERT_FALSE(all[2].activated);
            ASSERT_STR_EQ(all[2].role, "except");
        }
        size_t nr = 0;
        const toulmin_eval_result *items = toulmin_results_items(toulmin_run_result_results(rr), &nr);
        ASSERT_TRUE(nr == 1);
        if (nr == 1) {
            ASSERT_TRUE(items[0].applicability == 0.75);

        }
        toulmin_run_result_destroy(rr);
        toulmin_map_context_destroy(ctx);
        toulmin_graph_destroy(g);
    }
}

/* --- verdict 등록 API --- */

static void test_verdict_register(void) {
    static const double one = 1.0;
    toulmin_graph *g = toulmin_graph_create("reg");
    ASSERT_NULL(toulmin_graph_rule_verdict(g, NULL, NULL));
    ASSERT_NULL(toulmin_graph_counter_verdict(g, NULL, NULL));
    ASSERT_NULL(toulmin_graph_except_verdict(g, NULL, NULL));
    ASSERT_NULL(toulmin_graph_rule_verdict(NULL, vv_fn, NULL));
    toulmin_rule *a = toulmin_graph_rule_verdict(g, vv_fn, (void *)&one);
    ASSERT_NOT_NULL(a);
    /* 같은 (fn, user_data) → 중복 */
    ASSERT_NOT_NULL(toulmin_graph_counter_verdict(g, vv_fn, (void *)&one));
    /* bool 규칙과 verdict 규칙은 같은 user_data여도 별개 정체성 */
    ASSERT_NOT_NULL(toulmin_graph_rule(g, vb_fn, (void *)&one));
    toulmin_graph_destroy(g);
}

static void test_recursive(void) {
    toulmin_eval_option o = {.method=TOULMIN_RECURSIVE, .trace=true, .alpha=1.5, .n=2};
    toulmin_context *ctx = toulmin_map_context_create();
    toulmin_graph *g = toulmin_graph_create("mutual");
    struct probe pa = {1,0}, pb = {.4,0}, pe = {0,0};
    toulmin_rule *a = toulmin_graph_rule_verdict(g, probe_fn, &pa);
    toulmin_rule *b = toulmin_graph_rule_verdict(g, probe_fn, &pb);
    toulmin_rule *e = toulmin_graph_except_verdict(g, probe_fn, &pe);
    toulmin_rule_attacks_with_force(a, b, .7);
    toulmin_rule_attacks_with_force(b, a, .3);
    toulmin_rule_attacks_with_force(e, a, .25);
    toulmin_eval_result *r = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &r) == TOULMIN_ERR_CYCLE);
    ASSERT_TRUE(toulmin_graph_evaluate(g,ctx,&o,&r)==TOULMIN_ERR_CYCLE);
    struct probe pc={1,0};
    toulmin_rule *claim=toulmin_graph_rule_verdict(g,probe_fn,&pc);
    toulmin_rule_attacks(a,claim);
    ASSERT_TRUE(toulmin_graph_evaluate_trace(g,ctx,&o,&r)==TOULMIN_OK);
    double expected = (1.5 - 1) / (1.5 + 1);
    size_t n;
    const toulmin_eval_result *v;
    ASSERT_NEAR(r->verdict,expected,1e-11);
    ASSERT_TRUE(r->n_trace==4);
    ASSERT_NEAR(r->trace[1].verdict,1.0,1e-11);
    toulmin_eval_result_destroy(r);

    toulmin_run_result *rr = NULL;
    pa.calls = pb.calls = pe.calls = 0;
    ASSERT_TRUE(toulmin_graph_run(g, ctx, &o, &rr) == TOULMIN_OK);
    ASSERT_TRUE(pa.calls == 1 && pb.calls == 1 && pe.calls == 1);
    v = toulmin_results_items(toulmin_run_result_results(rr), &n);
    ASSERT_NEAR(v->verdict, expected, 1e-11);
    toulmin_run_result_destroy(rr);
    toulmin_rule_attacks(a,e);
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, &o, &r) == TOULMIN_ERR_CYCLE);
    toulmin_graph_destroy(g);

    g = toulmin_graph_create("self");
    a = toulmin_graph_rule_verdict(g, probe_fn, &pa);
    b = toulmin_graph_rule_verdict(g, probe_fn, &pb);
    toulmin_rule_attacks(a,a);
    toulmin_rule_attacks(a,b);
    o = (toulmin_eval_option){.method=TOULMIN_RECURSIVE};
    ASSERT_TRUE(toulmin_graph_evaluate(g,ctx,&o,&r) == TOULMIN_OK);
    v = r;
    ASSERT_NOT_NULL(v);
    ASSERT_NEAR(v->verdict, 1.4/sqrt(2)-1, 1e-11);
    toulmin_eval_result_destroy(r);
    o.alpha = 1e-10;
    ASSERT_TRUE(toulmin_graph_run(g,ctx,&o,&rr) == TOULMIN_ERR_CYCLE);
    ASSERT_NULL(rr);
    ASSERT_NOT_NULL(strstr(toulmin_graph_last_error(g),"did not converge"));
    toulmin_graph_destroy(g);

    g = toulmin_graph_create("dag");
    a = toulmin_graph_rule_verdict(g, probe_fn, &pa);
    e = toulmin_graph_counter_verdict(g, probe_fn, &pe);
    toulmin_rule_attacks(e,a);
    o = (toulmin_eval_option){.alpha=2, .n=2};
    ASSERT_TRUE(toulmin_graph_evaluate(g,ctx,&o,&r) == TOULMIN_OK);
    v = r;
    ASSERT_NEAR(v->verdict, 1.0, 1e-11);
    toulmin_eval_result_destroy(r);
    o.alpha = NAN;
    ASSERT_TRUE(toulmin_graph_evaluate(g,ctx,&o,&r) == TOULMIN_ERR_INVALID_ARG);
    o.alpha = 1;
    o.n = -1;
    ASSERT_TRUE(toulmin_graph_evaluate(g,ctx,&o,&r) == TOULMIN_ERR_INVALID_ARG);
    toulmin_graph_destroy(g);
    toulmin_map_context_destroy(ctx);
}

static void test_supports(void) {
    toulmin_context *ctx = toulmin_map_context_create();
    struct probe base = {0,0}, plus = {.5,0}, minus = {1,0};
    toulmin_graph *g = toulmin_graph_create("support");
    toulmin_rule *w = toulmin_graph_rule_verdict(g, probe_fn, &base);
    toulmin_rule *s = toulmin_graph_rule_verdict(g, probe_fn, &plus);
    toulmin_rule *a = toulmin_graph_counter_verdict(g, probe_fn, &minus);
    ASSERT_TRUE(toulmin_rule_supports(s, w) == TOULMIN_OK);
    toulmin_rule_attacks(a, w);
    toulmin_eval_option o = {.alpha=2, .n=2};
    toulmin_eval_result *r = NULL;
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, &o, &r) == TOULMIN_OK);
    ASSERT_NEAR(r->verdict, -.75/3.25, 1e-12);
    ASSERT_NEAR(r->applicability, 1.25/2.25, 1e-12);
    toulmin_eval_result_destroy(r);
    base.v = -1;
    minus.v = 0;
    ASSERT_TRUE(toulmin_graph_evaluate_trace(g, ctx, NULL, &r) == TOULMIN_OK);
    ASSERT_TRUE(r->trace[0].activated);
    ASSERT_NEAR(r->verdict, -1.0/3, 1e-12);
    toulmin_eval_result_destroy(r);
    toulmin_rule_supports_with_force(s, s, .5);
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, NULL, &r) == TOULMIN_ERR_CYCLE);
    o = (toulmin_eval_option){.method=TOULMIN_RECURSIVE};
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, &o, &r) == TOULMIN_OK);
    double x = (sqrt(5)-1)/2;
    ASSERT_NEAR(r->verdict, (x-1)/(x+1), 1e-11);
    toulmin_eval_result_destroy(r);
    toulmin_rule_attacks(s, w);
    ASSERT_TRUE(toulmin_graph_evaluate(g, ctx, &o, &r) == TOULMIN_ERR_DUPLICATE);
    ASSERT_TRUE(toulmin_rule_supports_with_force(s, w, NAN) == TOULMIN_ERR_INVALID_ARG);
    toulmin_map_context_destroy(ctx);
    toulmin_graph_destroy(g);
}

void test_verdict(void) {
    test_supports();
    test_recursive();
    test_bool_compat();
    test_verdict_range();
    test_partial_verdict();
    test_except_gate();
    test_attack_force();
    test_qualifier_nan();
    test_trace_rule_verdict();
    test_verdict_register();
}
