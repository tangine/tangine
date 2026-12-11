#define _POSIX_C_SOURCE 200809L   /* mkdtemp */

#include "test.h"

#include <toulmin/toulmin.h>

#include "../src/internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* 함수 계약 API(Go arg_test, opt_arg_test, specs_get/set_test, write/read_path_test, in_spec_*_test,
   resolve_*_test, string_list_spec_*_test, parse_usage*_test, validate_param_test, is_type_expr_test,
   registry_validate/check_test, validate_entry_test, kind_of_test, scan_rule_do_funcs_test) 이식. */

#define S(x) toulmin_value_string(x)
#define I(x) toulmin_value_int(x)

static toulmin_value *ref1(const char *a) { const char *p[] = { a }; return toulmin_value_ref(p, 1); }
static toulmin_value *ref2(const char *a, const char *b) { const char *p[] = { a, b }; return toulmin_value_ref(p, 2); }
static toulmin_value *map2(const char *k1, toulmin_value *v1, const char *k2, toulmin_value *v2) {
    toulmin_value *m = toulmin_value_map();
    toulmin_value_map_set(m, k1, v1);
    if (k2) toulmin_value_map_set(m, k2, v2);
    return m;
}
static toulmin_value *list2(toulmin_value *a, toulmin_value *b) {
    toulmin_value *l = toulmin_value_list();
    toulmin_value_list_append(l, a);
    if (b) toulmin_value_list_append(l, b);
    return l;
}
static toulmin_spec *in_path1(const char *name, const char *a) { const char *p[] = { a }; return toulmin_in_spec_path(name, p, 1); }
static toulmin_spec *in_path2(const char *name, const char *a, const char *b) { const char *p[] = { a, b }; return toulmin_in_spec_path(name, p, 2); }
static toulmin_spec *out_path1(const char *name, const char *a) { const char *p[] = { a }; return toulmin_out_spec(name, p, 1); }

static toulmin_context *new_ctx(void) {
    toulmin_context *c = toulmin_map_context_create();
    toulmin_map_context_set_value_destructor(c, toulmin_value_release);
    return c;
}
static void free_specs(toulmin_spec **s, size_t n) { for (size_t i = 0; i < n; i++) toulmin_spec_free(s[i]); }

/* err 메시지에 want가 들어 있는지 확인하고 err를 해제한다. */
static bool err_has(toulmin_error *err, const char *want) {
    bool ok = err && strstr(toulmin_error_message(err), want) != NULL;
    if (!ok) fprintf(stderr, "  want %s, got %s\n", want, err ? toulmin_error_message(err) : "<nil>");
    toulmin_error_free(err);
    return ok;
}

static void test_arg(void) {
    toulmin_context *ctx = new_ctx();
    ctx->set(ctx, "user", map2("id", I(7), "nick", toulmin_value_nil()));
    ctx->set(ctx, "null", toulmin_value_nil());
    toulmin_spec *specs[] = {
        toulmin_in_spec_value("code", I(403)),
        in_path2("id", "user", "id"),
        in_path2("gone", "user", "none"),
        in_path1("null-path", "null"),
        in_path2("null-field", "user", "nick"),
        toulmin_in_spec_value("null-lit", NULL),
        toulmin_in_spec_value("top-ref", ref1("none")),
        toulmin_in_spec_value("top-ref-nil", ref2("user", "nick")),
        toulmin_in_spec_value("map-ref", map2("a", ref2("user", "id"), "b", ref2("x", "y"))),
        toulmin_in_spec_value("slice-ref", list2(ref2("user", "id"), map2("c", ref1("z"), NULL, NULL))),
        toulmin_in_spec_value("ok-ref", map2("a", ref2("user", "id"), "n", ref2("user", "nick"))),
    };
    size_t n = sizeof specs / sizeof specs[0];
    toulmin_value *v;
    ASSERT_NULL(toulmin_arg(ctx, specs, n, "code", TOULMIN_VALUE_INT, &v));
    ASSERT_TRUE(toulmin_value_as_int(v) == 403);
    toulmin_value_release(v);
    ASSERT_NULL(toulmin_arg(ctx, specs, n, "id", TOULMIN_VALUE_INT, &v));
    ASSERT_TRUE(toulmin_value_as_int(v) == 7);
    toulmin_value_release(v);
    ASSERT_NULL(toulmin_arg(ctx, specs, n, "ok-ref", TOULMIN_VALUE_MAP, &v));
    toulmin_value *a = NULL, *nn = NULL;
    ASSERT_TRUE(toulmin_value_map_get(v, "a", &a) && toulmin_value_as_int(a) == 7);
    ASSERT_TRUE(toulmin_value_map_get(v, "n", &nn) && toulmin_value_is_nil(nn));
    toulmin_value_release(v);

    struct { const char *name, *want; } cases[] = {
        { "none", "toulmin: missing input \"none\"" },
        { "gone", "missing input \"gone\": path user.none absent" },
        { "null-path", "input \"null-path\": nil value" },
        { "null-field", "input \"null-field\": nil value" },
        { "null-lit", "input \"null-lit\": nil value" },
        { "top-ref", "input \"top-ref\": unresolved ref none" },
        { "top-ref-nil", "input \"top-ref-nil\": nil value" },
        { "map-ref", "input \"map-ref\": unresolved ref x.y" },
        { "slice-ref", "input \"slice-ref\": unresolved ref z" },
        { "code", "input \"code\": want string, got int64" },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        ASSERT_TRUE(err_has(toulmin_arg(ctx, specs, n, cases[i].name, TOULMIN_VALUE_STRING, &v), cases[i].want));
        ASSERT_NULL(v);
    }
    toulmin_spec *multi[] = { toulmin_in_spec_value("m", map2("b", ref1("q"), "a", ref1("p"))) };
    ASSERT_TRUE(err_has(toulmin_arg(ctx, multi, 1, "m", TOULMIN_VALUE_ANY, &v), "unresolved ref p, q"));
    free_specs(multi, 1);
    free_specs(specs, n);
    toulmin_map_context_destroy(ctx);
}

static void test_opt_arg(void) {
    toulmin_context *ctx = new_ctx();
    ctx->set(ctx, "user", map2("id", I(7), "nick", toulmin_value_nil()));
    toulmin_spec *specs[] = {
        toulmin_in_spec_value("ttl", I(60)),
        in_path2("gone", "user", "none"),
        in_path2("null-field", "user", "nick"),
        toulmin_in_spec_value("null-lit", NULL),
        toulmin_in_spec_value("top-ref", ref1("none")),
        toulmin_in_spec_value("map-ref", map2("a", ref2("user", "id"), "b", ref1("x"))),
        toulmin_in_spec_value("slice-ref", list2(ref2("user", "id"), ref1("x"))),
    };
    size_t n = sizeof specs / sizeof specs[0];
    toulmin_value *v;
    ASSERT_NULL(toulmin_opt_arg(ctx, specs, n, "ttl", TOULMIN_VALUE_INT, &v));
    ASSERT_TRUE(toulmin_value_as_int(v) == 60);
    toulmin_value_release(v);
    const char *absent[] = { "none", "gone", "null-field", "null-lit", "top-ref" };
    for (size_t i = 0; i < 5; i++) {
        ASSERT_NULL(toulmin_opt_arg(ctx, specs, n, absent[i], TOULMIN_VALUE_INT, &v));
        ASSERT_NULL(v);
    }
    ASSERT_NULL(toulmin_opt_arg(ctx, specs, n, "map-ref", TOULMIN_VALUE_MAP, &v));
    toulmin_value *x = NULL;
    ASSERT_TRUE(toulmin_value_map_get(v, "a", &x) && toulmin_value_as_int(x) == 7);
    ASSERT_TRUE(toulmin_value_map_get(v, "b", &x) && toulmin_value_is_nil(x));
    toulmin_value_release(v);
    ASSERT_NULL(toulmin_opt_arg(ctx, specs, n, "slice-ref", TOULMIN_VALUE_LIST, &v));
    ASSERT_TRUE(toulmin_value_as_int(toulmin_value_list_at(v, 0)) == 7);
    ASSERT_TRUE(toulmin_value_is_nil(toulmin_value_list_at(v, 1)));
    toulmin_value_release(v);
    ASSERT_TRUE(err_has(toulmin_opt_arg(ctx, specs, n, "ttl", TOULMIN_VALUE_STRING, &v), "want string, got int64"));
    free_specs(specs, n);
    toulmin_map_context_destroy(ctx);
}

static void test_specs_get(void) {
    toulmin_context *ctx = new_ctx();
    ctx->set(ctx, "exam-list", list2(I(1), NULL));
    toulmin_spec *specs[] = { out_path1("list", "x"), toulmin_in_spec_value("key", S("money")), in_path1("list", "exam-list") };
    toulmin_value *v;
    ASSERT_TRUE(toulmin_specs_get(ctx, specs, 3, "key", &v) && strcmp(toulmin_value_as_string(v, NULL), "money") == 0);
    toulmin_value_release(v);
    ASSERT_TRUE(toulmin_specs_get(ctx, specs, 3, "list", &v) && toulmin_value_len(v) == 1);
    toulmin_value_release(v);
    toulmin_spec *nested[] = { toulmin_in_spec_value("opts", map2("ids", list2(ref1("exam-list"), NULL), NULL, NULL)) };
    ASSERT_TRUE(toulmin_specs_get(ctx, nested, 1, "opts", &v));
    toulmin_value *ids = NULL;
    ASSERT_TRUE(toulmin_value_map_get(v, "ids", &ids) && toulmin_value_len(toulmin_value_list_at(ids, 0)) == 1);
    toulmin_value_release(v);
    toulmin_spec *top[] = { toulmin_in_spec_value("r", ref1("none")) };
    ASSERT_FALSE(toulmin_specs_get(ctx, top, 1, "r", &v));
    toulmin_spec *inner[] = { toulmin_in_spec_value("r", list2(ref1("none"), NULL)) };
    ASSERT_TRUE(toulmin_specs_get(ctx, inner, 1, "r", &v) && toulmin_value_is_nil(toulmin_value_list_at(v, 0)));
    toulmin_value_release(v);
    ASSERT_FALSE(toulmin_specs_get(ctx, specs, 3, "none", &v));
    ASSERT_NULL(v);
    free_specs(specs, 3);
    free_specs(nested, 1);
    free_specs(top, 1);
    free_specs(inner, 1);
    toulmin_map_context_destroy(ctx);
}

static void test_specs_set_and_write_path(void) {
    toulmin_context *ctx = new_ctx();
    toulmin_spec *specs[] = { in_path1("total", "in"), out_path1("total", "sum"), toulmin_out_spec("bad", NULL, 0) };
    ASSERT_NULL(toulmin_specs_set(ctx, specs, 3, "total", I(3)));
    ASSERT_TRUE(toulmin_value_as_int(ctx->get(ctx, "sum")) == 3);
    ASSERT_NULL(ctx->get(ctx, "in"));
    ASSERT_NULL(toulmin_specs_set(ctx, specs, 3, "none", I(1)));
    toulmin_error *e = toulmin_specs_set(ctx, specs, 3, "bad", I(1));
    ASSERT_NOT_NULL(e);
    toulmin_error_free(e);
    free_specs(specs, 3);

    /* writePath: copy-on-write */
    const char *pa[] = { "a" }, *pt[] = { "user", "token" }, *pi[] = { "user", "id" }, *pab[] = { "a", "b" };
    toulmin_spec *w[] = { toulmin_out_spec("a", pa, 1), toulmin_out_spec("t", pt, 2), toulmin_out_spec("i", pi, 2),
                          toulmin_out_spec("ab", pab, 2) };
    ASSERT_NULL(toulmin_specs_set(ctx, w, 4, "a", I(1)));
    ASSERT_NULL(toulmin_specs_set(ctx, w, 4, "t", S("t")));
    toulmin_value *old = toulmin_value_retain(ctx->get(ctx, "user"));
    ASSERT_NULL(toulmin_specs_set(ctx, w, 4, "i", I(1)));
    toulmin_value *cur = ctx->get(ctx, "user"), *x = NULL;
    ASSERT_TRUE(toulmin_value_map_get(cur, "token", &x) && strcmp(toulmin_value_as_string(x, NULL), "t") == 0);
    ASSERT_TRUE(toulmin_value_map_get(cur, "id", &x) && toulmin_value_as_int(x) == 1);
    ASSERT_TRUE(toulmin_value_len(old) == 1);
    toulmin_value_release(old);
    ASSERT_TRUE(err_has(toulmin_specs_set(ctx, w, 4, "ab", I(2)), "cannot write a[\"b\"]: ctx[\"a\"] is int64, not map[string]any"));
    free_specs(w, 4);
    toulmin_map_context_destroy(ctx);
}

static void test_spec_validate_and_names(void) {
    toulmin_spec *good[] = { toulmin_in_spec_value("a", S("x")), in_path1("a", "k"), in_path2("a", "k", "j"),
                             out_path1("a", "b") };
    for (size_t i = 0; i < 4; i++) {
        ASSERT_NULL(toulmin_spec_validate_error(good[i]));
        ASSERT_TRUE(good[i]->validate(good[i]) == TOULMIN_OK);
    }
    const char *p3[] = { "a", "b", "c" }, *pe[] = { "" }, *pxe[] = { "x", "" };
    toulmin_spec *bad[] = { toulmin_in_spec_value("", NULL), toulmin_in_spec_path("a", p3, 3), toulmin_in_spec_path("a", pe, 1),
                            out_path1("", "a"), toulmin_out_spec("a", NULL, 0), toulmin_out_spec("a", pxe, 2),
                            toulmin_new_string_list_spec("", NULL, 0) };
    for (size_t i = 0; i < 7; i++) {
        toulmin_error *e = toulmin_spec_validate_error(bad[i]);
        ASSERT_NOT_NULL(e);
        toulmin_error_free(e);
        ASSERT_TRUE(bad[i]->validate(bad[i]) != TOULMIN_OK);
    }
    ASSERT_TRUE(err_has(toulmin_spec_validate_error(bad[6]), "name is empty"));
    ASSERT_STR_EQ(good[0]->name(good[0]), "in:a");
    ASSERT_STR_EQ(good[3]->name(good[3]), "out:a");
    ASSERT_STR_EQ(toulmin_in_spec_name(good[0]), "a");
    ASSERT_NULL(toulmin_in_spec_name(good[3]));
    ASSERT_STR_EQ(toulmin_out_spec_name(good[3]), "a");
    /* 값이 다르면 규칙 정체성(id)도 다르다(Go ruleID의 json.Marshal 대응) */
    toulmin_spec *other = toulmin_in_spec_value("a", S("y"));
    ASSERT_TRUE(strcmp(good[0]->id(good[0]), other->id(other)) != 0);
    toulmin_spec_free(other);
    free_specs(good, 4);
    free_specs(bad, 7);

    /* StringListSpec은 항목을 복사한다 */
    char item[] = "a";
    const char *items[] = { item };
    toulmin_spec *l = toulmin_new_string_list_spec("list", items, 1);
    item[0] = 'z';
    size_t n;
    const char *const *got = toulmin_string_list_spec_items(l, &n);
    ASSERT_TRUE(n == 1 && strcmp(got[0], "a") == 0);
    ASSERT_STR_EQ(l->name(l), "list");
    ASSERT_NULL(toulmin_spec_validate_error(l));
    toulmin_spec_free(l);
}

static void test_resolve(void) {
    toulmin_context *ctx = new_ctx();
    ctx->set(ctx, "user", map2("id", I(7), NULL, NULL));
    ctx->set(ctx, "k", S("v"));
    /* 원본 값은 바뀌지 않는다 */
    toulmin_value *lit = map2("opts", map2("user-id", ref2("user", "id"), NULL, NULL), "list", list2(I(1), ref2("user", "id")));
    toulmin_spec *s[] = { toulmin_in_spec_value("x", toulmin_value_retain(lit)) };
    toulmin_value *v;
    ASSERT_TRUE(toulmin_specs_get(ctx, s, 1, "x", &v));
    toulmin_value *opts = NULL, *uid = NULL, *list = NULL;
    ASSERT_TRUE(toulmin_value_map_get(v, "opts", &opts) && toulmin_value_map_get(opts, "user-id", &uid) && toulmin_value_as_int(uid) == 7);
    ASSERT_TRUE(toulmin_value_map_get(v, "list", &list) && toulmin_value_as_int(toulmin_value_list_at(list, 1)) == 7);
    toulmin_value_release(v);
    ASSERT_TRUE(toulmin_value_map_get(lit, "opts", &opts) && toulmin_value_map_get(opts, "user-id", &uid) &&
                toulmin_value_kind_of(uid) == TOULMIN_VALUE_REF);
    toulmin_value_release(lit);
    free_specs(s, 1);
    /* 참조가 없는 값은 그대로(같은 포인터) */
    toulmin_value *plain = list2(I(1), I(2));
    toulmin_spec *p[] = { toulmin_in_spec_value("p", toulmin_value_retain(plain)) };
    ASSERT_TRUE(toulmin_specs_get(ctx, p, 1, "p", &v) && v == plain);
    toulmin_value_release(v);
    toulmin_value_release(plain);
    free_specs(p, 1);
    /* readPath: 1단계, 없는 키, 2단계 */
    toulmin_spec *rp[] = { in_path1("a", "user"), in_path2("b", "none", "x"), in_path2("c", "user", "id"), in_path1("d", "k") };
    ASSERT_TRUE(toulmin_specs_get(ctx, rp, 4, "a", &v) && !toulmin_value_is_nil(v));
    toulmin_value_release(v);
    ASSERT_FALSE(toulmin_specs_get(ctx, rp, 4, "b", &v));
    ASSERT_TRUE(toulmin_specs_get(ctx, rp, 4, "c", &v) && toulmin_value_as_int(v) == 7);
    toulmin_value_release(v);
    ASSERT_TRUE(toulmin_specs_get(ctx, rp, 4, "d", &v) && strcmp(toulmin_value_as_string(v, NULL), "v") == 0);
    toulmin_value_release(v);
    free_specs(rp, 4);
    /* readRef: 세 단계, 중간 단계 없음 */
    ctx->set(ctx, "deep", map2("profile", map2("UserID", S("u7"), NULL, NULL), NULL, NULL));
    const char *p3[] = { "deep", "profile", "UserID" }, *pm[] = { "deep", "none", "x" };
    toulmin_spec *rr[] = { toulmin_in_spec_value("a", toulmin_value_ref(p3, 3)), toulmin_in_spec_value("b", toulmin_value_ref(pm, 3)) };
    ASSERT_TRUE(toulmin_specs_get(ctx, rr, 2, "a", &v) && strcmp(toulmin_value_as_string(v, NULL), "u7") == 0);
    toulmin_value_release(v);
    ASSERT_FALSE(toulmin_specs_get(ctx, rr, 2, "b", &v));
    free_specs(rr, 2);
    /* specs.input: 이름이 같은 첫 InSpec */
    toulmin_spec *inp[] = { toulmin_out_spec("a", NULL, 0), toulmin_in_spec_value("b", NULL), toulmin_in_spec_value("a", I(1)) };
    ASSERT_TRUE(toulmin_specs_get(ctx, inp, 3, "a", &v) && toulmin_value_as_int(v) == 1);
    toulmin_value_release(v);
    free_specs(inp, 3);
    toulmin_map_context_destroy(ctx);
}

static void test_fact(void) {
    toulmin_value *f = toulmin_fact(S("a"), I(1), I(2));
    toulmin_value *x = NULL;
    ASSERT_TRUE(toulmin_value_map_get(f, "Where", &x) && strcmp(toulmin_value_as_string(x, NULL), "a") == 0);
    ASSERT_TRUE(toulmin_value_map_get(f, "Expected", &x) && toulmin_value_as_int(x) == 1);
    ASSERT_TRUE(toulmin_value_map_get(f, "Actual", &x) && toulmin_value_as_int(x) == 2);
    toulmin_value_release(f);
}

static void test_parse_usage(void) {
    toulmin_usage u;
    ASSERT_NULL(toulmin_parse_usage("in:\n  list: \"[]map[string]any\"\n  key: string\nout:\n  total: int64\n", &u));
    ASSERT_TRUE(u.n_in == 2 && u.n_out == 1);
    if (u.n_in == 2 && u.n_out == 1) {
        ASSERT_STR_EQ(u.in[0].name, "list"); ASSERT_STR_EQ(u.in[0].type, "[]map[string]any");
        ASSERT_STR_EQ(u.in[1].name, "key");  ASSERT_STR_EQ(u.in[1].type, "string");
        ASSERT_STR_EQ(u.out[0].name, "total"); ASSERT_STR_EQ(u.out[0].type, "int64");
    }
    toulmin_usage_free(&u);
    ASSERT_NULL(toulmin_parse_usage("", &u));
    ASSERT_TRUE(!u.has_in && !u.has_out);
    ASSERT_NULL(toulmin_parse_usage(NULL, &u));
    struct { const char *src, *msg; } bad[] = {
        { "in: [", "usage:" },
        { "just text", "top level" },
        { "foo: {}", "unknown key" },
        { "in:\n  A: string", "kebab" },
        { "in: {}\nin: {}", "duplicate \"in\"" },
        { "out: {}\nout: {}", "duplicate \"out\"" },
        { "in: {}\nout: {}\nx: 1", "unknown key \"x\"" },
        { "out: 3", "must be a map" },
        { "in: [a]", "must be a map" },
        { "in:\n  a: [x]", "type must be a string" },
        { "in:\n  a: string\n  a: int64", "duplicate name" },
        { "in:\n  user-id: \"1+2\"", "not a Go type" },
        { "in:\n  \"*\": any\n  a: int64", "must be the only name" },
        { "in:\n  a: int64\n  \"*\": any", "must be the only name" },
        { "out:\n  \"*\": any", "allowed only in in:" },
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        bool ok = err_has(toulmin_parse_usage(bad[i].src, &u), bad[i].msg);
        if (!ok) fprintf(stderr, "  src %s\n", bad[i].src);
        ASSERT_TRUE(ok);
        ASSERT_TRUE(u.n_in == 0 && u.n_out == 0 && !u.has_in && !u.has_out);
    }
    ASSERT_NULL(toulmin_parse_usage("out:\n  a: int64\nin:\n  b: string\n", &u));
    ASSERT_TRUE(u.n_out == 1 && u.n_in == 1 && strcmp(u.out[0].name, "a") == 0 && strcmp(u.in[0].name, "b") == 0);
    toulmin_usage_free(&u);
    ASSERT_NULL(toulmin_parse_usage("in:\n  token-hash: string\n  user-id: int64\n", &u));
    ASSERT_TRUE(u.n_in == 2 && strcmp(u.in[1].name, "user-id") == 0);
    toulmin_usage_free(&u);
    ASSERT_NULL(toulmin_parse_usage("in:\n  \"*\": any\n", &u));
    ASSERT_TRUE(u.n_in == 1 && strcmp(u.in[0].name, "*") == 0 && strcmp(u.in[0].type, "any") == 0);
    toulmin_usage_free(&u);
    ASSERT_NULL(toulmin_parse_usage("in: {}\n", &u));
    ASSERT_TRUE(u.has_in && u.n_in == 0 && !u.has_out);
    toulmin_usage_free(&u);
    /* 주석·흐름 맵·따옴표 */
    ASSERT_NULL(toulmin_parse_usage("# c\nin: {a: string, 'b-c': \"*T\"}  # tail\n", &u));
    ASSERT_TRUE(u.n_in == 2 && strcmp(u.in[1].name, "b-c") == 0 && strcmp(u.in[1].type, "*T") == 0);
    toulmin_usage_free(&u);
}

static void test_validate_param_and_type_expr(void) {
    const char *good[][2] = { { "a", "string" }, { "user-id", "int64" }, { "x2-y", "[]map[string]any" },
                              { "t", "*time.Time" }, { "*", "any" } };
    for (size_t i = 0; i < 5; i++) ASSERT_NULL(toulmin__validate_param("in", good[i][0], good[i][1]));
    const char *bad[][2] = { { "userId", "string" }, { "a_b", "string" }, { "-a", "string" }, { "a-", "string" },
                             { "a", "[[" }, { "a", "1" }, { "a", "" }, { "*", "1" } };
    for (size_t i = 0; i < 8; i++) {
        toulmin_error *e = toulmin__validate_param("in", bad[i][0], bad[i][1]);
        ASSERT_NOT_NULL(e);
        toulmin_error_free(e);
    }
    toulmin_error *e = toulmin__validate_param("out", "*", "any");
    ASSERT_NOT_NULL(e);
    toulmin_error_free(e);
    struct { const char *src; bool want; } cases[] = {
        { "int64", true }, { "time.Time", true }, { "*T", true }, { "[]byte", true }, { "[2]int", true },
        { "map[string]any", true }, { "chan int", true }, { "func() error", true }, { "interface{}", true },
        { "struct{}", true }, { "List[int]", true }, { "Pair[int, string]", true },
        { "1", false }, { "a + b", false }, { "f()", false },
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        bool got = toulmin__is_type_expr(cases[i].src);
        if (got != cases[i].want) fprintf(stderr, "  type expr %s\n", cases[i].src);
        ASSERT_TRUE(got == cases[i].want);
    }
}

/* Go reg_rule_test/reg_bool_test/reg_do_test의 RegRule/RegBool/RegDo 대응 */
toulmin_status test_reg_rule(toulmin_context *ctx, toulmin_spec *const *specs, size_t n_specs, void *user_data,
                             double *out_verdict, void **out_evidence);
toulmin_status test_reg_rule(toulmin_context *ctx, toulmin_spec *const *specs, size_t n_specs, void *user_data,
                             double *out_verdict, void **out_evidence) {
    (void)ctx; (void)specs; (void)n_specs; (void)user_data;
    *out_verdict = 1;
    *out_evidence = NULL;
    return TOULMIN_OK;
}
toulmin_error *test_reg_do(toulmin_context *ctx, toulmin_spec *const *specs, size_t n_specs, void *user_data);
toulmin_error *test_reg_do(toulmin_context *ctx, toulmin_spec *const *specs, size_t n_specs, void *user_data) {
    (void)ctx; (void)specs; (void)n_specs; (void)user_data;
    return NULL;
}

static void test_registry_validate(void) {
    toulmin_func_entry ok_entries[] = {
        { "RegRule", test_reg_rule, NULL, "in:\n  a: string\n" },
        { "RegBool", test_reg_rule, NULL, "in:\n  \"*\": any\n" },
        { "RegDo", NULL, test_reg_do, "in:\n  a: string\nout:\n  a: int64\n" },
    };
    toulmin_registry ok = { ok_entries, 3 };
    ASSERT_NULL(toulmin_registry_validate(&ok));
    ASSERT_TRUE(toulmin_registry_find(&ok, "RegDo") == &ok_entries[2]);
    ASSERT_NULL(toulmin_registry_find(&ok, "none"));
    toulmin_func_entry bad_entries[] = { { "B", NULL, NULL, NULL }, { "A", test_reg_rule, test_reg_do, NULL } };
    toulmin_registry bad = { bad_entries, 2 };
    toulmin_error *e = toulmin_registry_validate(&bad);
    ASSERT_NOT_NULL(e);
    if (e) {
        const char *m = toulmin_error_message(e), *a = strstr(m, "A:"), *b = strstr(m, "B:");
        ASSERT_TRUE(a && b && a < b);
        toulmin_error_free(e);
    }
    /* validateEntry */
    toulmin_func_entry c1 = { "RegDo", NULL, test_reg_do, "out:\n  x: int64\n" };
    toulmin_func_entry c2 = { "X", NULL, NULL, NULL };
    toulmin_func_entry c3 = { "RegDo", NULL, test_reg_do, "in:\n  Bad: string\n" };
    toulmin_func_entry c4 = { "RegRule", test_reg_rule, NULL, "out:\n  x: int64\n" };
    ASSERT_NULL(toulmin_registry_validate(&(toulmin_registry){ &c1, 1 }));
    ASSERT_TRUE(err_has(toulmin_registry_validate(&(toulmin_registry){ &c2, 1 }), "X: set exactly one"));
    ASSERT_TRUE(err_has(toulmin_registry_validate(&(toulmin_registry){ &c3, 1 }), "kebab"));
    ASSERT_TRUE(err_has(toulmin_registry_validate(&(toulmin_registry){ &c4, 1 }), "rule has no out"));
    /* KindOf */
    ASSERT_TRUE(toulmin_kind_of(&ok_entries[0]) == TOULMIN_KIND_RULE);
    ASSERT_TRUE(toulmin_kind_of(&ok_entries[2]) == TOULMIN_KIND_DO);
    ASSERT_TRUE(toulmin_kind_of(&c2) == TOULMIN_KIND_INVALID);
    ASSERT_TRUE(toulmin_kind_of(&bad_entries[1]) == TOULMIN_KIND_INVALID);
    ASSERT_TRUE(toulmin_kind_of(NULL) == TOULMIN_KIND_INVALID);
}

static void write_file(const char *dir, const char *name, const char *src) {
    char p[512];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "w");
    if (!f) return;
    fputs(src, f);
    fclose(f);
}

#define RULE_SIG "(toulmin_context *ctx, toulmin_spec *const *specs, size_t n, void *ud, double *v, void **ev)"
#define DO_SIG   "(toulmin_context *ctx, toulmin_spec *const *specs, size_t n, void *ud)"

static void test_scan_and_check(void) {
    char dir[] = "build/test_scan_XXXXXX";
    if (!mkdtemp(dir)) { ASSERT_TRUE(false); return; }
    write_file(dir, "b.c", "#include <toulmin/toulmin.h>\ntoulmin_error *b" DO_SIG " { return NULL; }\n");
    write_file(dir, "a.c", "/* x { */\ntoulmin_status a" RULE_SIG " { return TOULMIN_OK; }\n"
                           "static toulmin_status hidden" RULE_SIG " { return TOULMIN_OK; }\n"
                           "toulmin_status proto" RULE_SIG ";\nint other(void) { return 0; }\n");
    write_file(dir, "test_a.c", "toulmin_error *t" DO_SIG " { return NULL; }\n");
    write_file(dir, "notes.txt", "toulmin_error *n" DO_SIG " { return NULL; }\n");
    char sub[512];
    snprintf(sub, sizeof sub, "%s/sub.c", dir);
    mkdir(sub, 0755);
    char **names;
    size_t n;
    ASSERT_NULL(toulmin__scan_rule_do_funcs(dir, &names, &n));
    ASSERT_TRUE(n == 2 && strcmp(names[0], "a") == 0 && strcmp(names[1], "b") == 0);
    for (size_t i = 0; i < n; i++) free(names[i]);
    free(names);

    /* Registry.Check */
    char dir2[] = "build/test_check_XXXXXX";
    if (!mkdtemp(dir2)) { ASSERT_TRUE(false); return; }
    write_file(dir2, "a.c", "toulmin_status pkg_reg_rule" RULE_SIG " { return TOULMIN_OK; }\n"
                            "toulmin_error *pkg_reg_do" DO_SIG " { return NULL; }\n");
    toulmin_func_entry full_e[] = { { "RegRule", test_reg_rule, NULL, NULL }, { "RegDo", NULL, test_reg_do, NULL } };
    ASSERT_NULL(toulmin_registry_check(&(toulmin_registry){ full_e, 2 }, dir2));
    toulmin_func_entry part_e[] = { { "RegRule", test_reg_rule, NULL, NULL }, { "RegBool", test_reg_rule, NULL, "x: 1" } };
    toulmin_error *e = toulmin_registry_check(&(toulmin_registry){ part_e, 2 }, dir2);
    const char *msgs[] = { "pkg_reg_do: exported rule/do func is missing", "RegBool: in Funcs but not", "RegBool: usage" };
    for (size_t i = 0; i < 3; i++) {
        bool has = e && strstr(toulmin_error_message(e), msgs[i]);
        if (!has) fprintf(stderr, "  want %s in %s\n", msgs[i], e ? toulmin_error_message(e) : "<nil>");
        ASSERT_TRUE(has);
    }
    toulmin_error_free(e);
    char missing[512];
    snprintf(missing, sizeof missing, "%s/missing", dir2);
    e = toulmin_registry_check(&(toulmin_registry){ full_e, 2 }, missing);
    ASSERT_NOT_NULL(e);
    toulmin_error_free(e);
    /* 괄호 짝이 맞지 않는 파일은 오류(Go 구문 오류 대응) */
    write_file(dir, "z.c", "toulmin_error *z" DO_SIG " {\n");
    ASSERT_TRUE(err_has(toulmin__scan_rule_do_funcs(dir, &names, &n), "unbalanced"));
    /* 약어 snake_case */
    const char *sn[][2] = { { "VerifyOTP", "verify_otp" }, { "IsIPInList", "is_ip_in_list" }, { "JSONStatus", "json_status" },
                            { "Get", "get" }, { "Base64Encode", "base64_encode" } };
    for (size_t i = 0; i < 5; i++) {
        char *s = toulmin__snake(sn[i][0]);
        ASSERT_TRUE(s && strcmp(s, sn[i][1]) == 0);
        free(s);
    }
}

void test_contract(void) {
    test_arg();
    test_opt_arg();
    test_specs_get();
    test_specs_set_and_write_path();
    test_spec_validate_and_names();
    test_resolve();
    test_fact();
    test_parse_usage();
    test_validate_param_and_type_expr();
    test_registry_validate();
    test_scan_and_check();
}
