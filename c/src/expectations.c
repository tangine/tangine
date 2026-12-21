#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include "internal.h"

#include <stdarg.h>
#include <stdio.h>

/* buf/len 방어 후 vsnprintf. errbuf NULL 허용 계약을 일괄 처리. */
void tangine__fmt(char *buf, size_t len, const char *fmt, ...) {
    if (!buf || len == 0) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, len, fmt, ap);
    va_end(ap);
}

tangine_expectation tangine_verdict_above(double v) {
    return (tangine_expectation){ TANGINE_EXPECT_ABOVE, v, 0 };
}

tangine_expectation tangine_verdict_at_most(double v) {
    return (tangine_expectation){ TANGINE_EXPECT_AT_MOST, v, 0 };
}

tangine_expectation tangine_verdict_between(double lo, double hi) {
    return (tangine_expectation){ TANGINE_EXPECT_BETWEEN, lo, hi };
}

tangine_expectation tangine_no_result(void) {
    return (tangine_expectation){ TANGINE_EXPECT_NO_RESULT, 0, 0 };
}

/* 통과: TANGINE_OK. 실패: TANGINE_ERR_INVALID_ARG + errbuf에 사유(NULL 허용).
   경계 의미는 py expectations.py와 일치: >, <=, lo<v<=hi, 결과 0건. */
tangine_status tangine_expect_check(const tangine_eval_result *results, tangine_expectation e,
                          char *errbuf, size_t errlen) {
    size_t n = results != NULL;

    if (e.kind == TANGINE_EXPECT_NO_RESULT) {
        if (n == 0) return TANGINE_OK;
        tangine__fmt(errbuf, errlen, "expected no results, got %zu", n);
        return TANGINE_ERR_INVALID_ARG;
    }
    if (n == 0) {
        tangine__fmt(errbuf, errlen, "expected at least one result");
        return TANGINE_ERR_INVALID_ARG;
    }

    double v = results->verdict;
    switch (e.kind) {
    case TANGINE_EXPECT_ABOVE:
        if (v > e.lo) return TANGINE_OK;
        tangine__fmt(errbuf, errlen, "expected verdict > %g, got %g", e.lo, v);
        break;
    case TANGINE_EXPECT_AT_MOST:
        if (v <= e.lo) return TANGINE_OK;
        tangine__fmt(errbuf, errlen, "expected verdict <= %g, got %g", e.lo, v);
        break;
    case TANGINE_EXPECT_BETWEEN:
        if (v > e.lo && v <= e.hi) return TANGINE_OK;
        tangine__fmt(errbuf, errlen, "expected %g < verdict <= %g, got %g",
                e.lo, e.hi, v);
        break;
    default:
        tangine__fmt(errbuf, errlen, "unknown expectation kind %d", (int)e.kind);
        break;
    }
    return TANGINE_ERR_INVALID_ARG;
}
