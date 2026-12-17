#include "test.h"

#include <toulmin/toulmin.h>

/* 최소 규칙 함수 스텁 — 항상 활성. */
static toulmin_status always_true(toulmin_context *ctx, toulmin_spec *const *specs, size_t n,
                             void *ud, bool *out_activated, void **out_evidence) {
    (void)ctx; (void)specs; (void)n; (void)ud;
    *out_activated = true;
    *out_evidence = NULL;
    return TOULMIN_OK;
}

static toulmin_status other_fn(toulmin_context *ctx, toulmin_spec *const *specs, size_t n,
                          void *ud, bool *out_activated, void **out_evidence) {
    (void)ctx; (void)specs; (void)n; (void)ud;
    *out_activated = false;
    *out_evidence = NULL;
    return TOULMIN_OK;
}

/* --- with 테스트용 최소 toulmin_spec 스텁 --- */
static const char *stub_spec_name(const toulmin_spec *self)     { (void)self; return "StubSpec"; }
static toulmin_status   stub_spec_validate(const toulmin_spec *self) { (void)self; return TOULMIN_OK; }
static const char *stub_spec_id(const toulmin_spec *self)       { (void)self; return "StubSpec{v=1}"; }

/* validate가 실패하는 스펙(with 지연 오류 검증용) */
static toulmin_status   bad_spec_validate(const toulmin_spec *self)  { (void)self; return TOULMIN_ERR_INVALID_ARG; }

/* 등록 + 중복 검출: 같은 (fn,ud)는 중복, ud가 다르면 별개. */
static void test_register_and_duplicate(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    ASSERT_NOT_NULL(g);

    toulmin_rule *r1 = toulmin_graph_rule(g, always_true, NULL);
    ASSERT_NOT_NULL(r1);

    /* 같은 (fn, user_data) 쌍 재등록 → 평가 시 중복 + "duplicate" */
    toulmin_rule *dup = toulmin_graph_rule(g, always_true, NULL);
    ASSERT_NOT_NULL(dup);
    toulmin_context *ctx=toulmin_map_context_create();
    toulmin_eval_result *out=NULL;
    toulmin_rule_attacks(dup,r1);
    ASSERT_TRUE(toulmin_graph_evaluate(g,ctx,NULL,&out)==TOULMIN_ERR_DUPLICATE);
    toulmin_map_context_destroy(ctx);
    ASSERT_NOT_NULL(strstr(toulmin_graph_last_error(g), "duplicate"));

    /* user_data가 다르면 별개 규칙 */
    static int tag;
    toulmin_rule *r2 = toulmin_graph_counter(g, always_true, &tag);
    ASSERT_NOT_NULL(r2);

    /* 다른 함수도 별개 규칙 */
    toulmin_rule *r3 = toulmin_graph_except(g, other_fn, NULL);
    ASSERT_NOT_NULL(r3);

    /* fn == NULL → 등록 실패 */
    ASSERT_NULL(toulmin_graph_rule(g, NULL, NULL));

    toulmin_graph_destroy(g);
}

/* qualifier 범위 위반은 지연 처리 — self를 그대로 반환(체인 유지), 크래시 없음. */
static void test_qualifier_range_deferred(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_rule *r = toulmin_graph_rule(g, always_true, NULL);
    ASSERT_NOT_NULL(r);

    ASSERT_PTR_EQ(toulmin_rule_qualifier(r, 1.5), r);   /* 범위 초과 — 체인 유지 */
    ASSERT_PTR_EQ(toulmin_rule_qualifier(r, -0.1), r);  /* 범위 미만 — 체인 유지 */
    ASSERT_PTR_EQ(toulmin_rule_qualifier(r, 0.8), r);   /* 정상 — 체인 유지 */

    /* NULL 안전 */
    ASSERT_NULL(toulmin_rule_qualifier(NULL, 0.5));

    toulmin_graph_destroy(g);
}

/* with는 규칙 ID를 바꾼다(spec 정체성 반영). */
static void test_with_changes_id(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_rule *r = toulmin_graph_rule(g, always_true, NULL);
    ASSERT_NOT_NULL(r);

    const char *before = toulmin_rule_id(r);
    ASSERT_NOT_NULL(before);
    /* strdup 없이 비교 위해 스냅샷 저장(before는 with 후 free됨) */
    char snapshot[256];
    strncpy(snapshot, before, sizeof snapshot - 1);
    snapshot[sizeof snapshot - 1] = '\0';

    toulmin_spec spec = { stub_spec_name, stub_spec_validate, stub_spec_id, NULL };
    toulmin_rule *chained = toulmin_rule_with(r, &spec);
    ASSERT_PTR_EQ(chained, r);   /* 체이닝 — self 반환 */

    const char *after = toulmin_rule_id(r);
    ASSERT_NOT_NULL(after);
    ASSERT_FALSE(strcmp(snapshot, after) == 0);       /* ID가 바뀜 */
    ASSERT_NOT_NULL(strstr(after, "StubSpec{v=1}"));  /* spec 정체성 포함 */

    toulmin_graph_destroy(g);
}

/* with 오류(NULL spec / validate 실패)는 지연 처리 — self 반환, builder 오류 래치. */
static void test_with_deferred_errors(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_rule *r = toulmin_graph_rule(g, always_true, NULL);
    ASSERT_NOT_NULL(r);

    ASSERT_PTR_EQ(toulmin_rule_with(r, NULL), r);   /* NULL spec — self 반환 */

    toulmin_spec bad = { stub_spec_name, bad_spec_validate, NULL, NULL };
    ASSERT_PTR_EQ(toulmin_rule_with(r, &bad), r);   /* validate 실패 — self 반환 */
    ASSERT_NOT_NULL(strstr(toulmin_graph_last_error(g), "invalid"));

    /* NULL 안전 */
    ASSERT_NULL(toulmin_rule_with(NULL, &bad));

    toulmin_graph_destroy(g);
}

/* attacks: 유효 간선은 TOULMIN_OK, NULL/교차 그래프는 TOULMIN_ERR_INVALID_ARG. */
static void test_attacks(void) {
    toulmin_graph *g = toulmin_graph_create("test");
    toulmin_rule *a = toulmin_graph_rule(g, always_true, NULL);
    toulmin_rule *b = toulmin_graph_counter(g, other_fn, NULL);
    ASSERT_NOT_NULL(a);
    ASSERT_NOT_NULL(b);

    ASSERT_TRUE(toulmin_rule_attacks(b, a) == TOULMIN_OK);

    /* NULL 인자 */
    ASSERT_TRUE(toulmin_rule_attacks(NULL, a) == TOULMIN_ERR_INVALID_ARG);
    ASSERT_TRUE(toulmin_rule_attacks(a, NULL) == TOULMIN_ERR_INVALID_ARG);

    /* 교차 그래프 */
    toulmin_graph *g2 = toulmin_graph_create("other");
    toulmin_rule *c = toulmin_graph_rule(g2, always_true, NULL);
    ASSERT_NOT_NULL(c);
    ASSERT_TRUE(toulmin_rule_attacks(a, c) == TOULMIN_ERR_INVALID_ARG);

    toulmin_graph_destroy(g);
    toulmin_graph_destroy(g2);
}

void test_graph(void) {
    test_register_and_duplicate();
    test_qualifier_range_deferred();
    test_with_changes_id();
    test_with_deferred_errors();
    test_attacks();
}
