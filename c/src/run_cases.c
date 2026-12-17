#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include "internal.h"

/* 테이블 주도 케이스를 순서대로 실행한다. 첫 실패에서 중단하며
   errbuf에 "[케이스명] 사유"를 기록한다(errbuf NULL 허용). */
toulmin_status toulmin_run_cases(toulmin_graph *g, const toulmin_test_case *cases, size_t n,
                       char *errbuf, size_t errlen) {
    if (!g || (!cases && n > 0)) return TOULMIN_ERR_INVALID_ARG;

    for (size_t i = 0; i < n; i++) {
        const toulmin_test_case *tc = &cases[i];
        toulmin_context *ctx = tc->ctx ? tc->ctx : toulmin_map_context_create();
        if (!ctx) {
            toulmin__fmt(errbuf, errlen, "[%s] context create failed", tc->name);
            return TOULMIN_ERR_NOMEM;
        }

        toulmin_eval_result *res = NULL;
        toulmin_status st = toulmin_graph_evaluate(g, ctx, tc->opt, &res);
        if (st != TOULMIN_OK) {
            toulmin__fmt(errbuf, errlen, "[%s] evaluate: %s",
                    tc->name, toulmin_graph_last_error(g));
        } else {
            char why[160];
            st = toulmin_expect_check(res, tc->expect, why, sizeof why);
            if (st != TOULMIN_OK) toulmin__fmt(errbuf, errlen, "[%s] %s", tc->name, why);
        }

        toulmin_eval_result_destroy(res);
        if (!tc->ctx) toulmin_map_context_destroy(ctx);
        if (st != TOULMIN_OK) return st;
    }
    return TOULMIN_OK;
}
