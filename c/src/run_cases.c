#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include "internal.h"

/* 테이블 주도 케이스를 순서대로 실행한다. 첫 실패에서 중단하며
   errbuf에 "[케이스명] 사유"를 기록한다(errbuf NULL 허용). */
tangine_status tangine_run_cases(tangine_graph *g, const tangine_test_case *cases, size_t n,
                       char *errbuf, size_t errlen) {
    if (!g || (!cases && n > 0)) return TANGINE_ERR_INVALID_ARG;

    for (size_t i = 0; i < n; i++) {
        const tangine_test_case *tc = &cases[i];
        tangine_context *ctx = tc->ctx ? tc->ctx : tangine_map_context_create();
        if (!ctx) {
            tangine__fmt(errbuf, errlen, "[%s] context create failed", tc->name);
            return TANGINE_ERR_NOMEM;
        }

        tangine_eval_result *res = NULL;
        tangine_status st = tangine_graph_evaluate(g, ctx, tc->opt, &res);
        if (st != TANGINE_OK) {
            tangine__fmt(errbuf, errlen, "[%s] evaluate: %s",
                    tc->name, tangine_graph_last_error(g));
        } else {
            char why[160];
            st = tangine_expect_check(res, tc->expect, why, sizeof why);
            if (st != TANGINE_OK) tangine__fmt(errbuf, errlen, "[%s] %s", tc->name, why);
        }

        tangine_eval_result_destroy(res);
        if (!tc->ctx) tangine_map_context_destroy(ctx);
        if (st != TANGINE_OK) return st;
    }
    return TANGINE_OK;
}
