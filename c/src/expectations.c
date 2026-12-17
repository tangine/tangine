#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include "internal.h"

#include <stdarg.h>
#include <stdio.h>

/* buf/len 방어 후 vsnprintf. errbuf NULL 허용 계약을 일괄 처리. */
void toulmin__fmt(char *buf, size_t len, const char *fmt, ...) {
    if (!buf || len == 0) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, len, fmt, ap);
    va_end(ap);
}

toulmin_expectation toulmin_verdict_above(double v) {
    return (toulmin_expectation){ TOULMIN_EXPECT_ABOVE, v, 0 };
}

toulmin_expectation toulmin_verdict_at_most(double v) {
    return (toulmin_expectation){ TOULMIN_EXPECT_AT_MOST, v, 0 };
}

toulmin_expectation toulmin_verdict_between(double lo, double hi) {
    return (toulmin_expectation){ TOULMIN_EXPECT_BETWEEN, lo, hi };
}

toulmin_expectation toulmin_no_result(void) {
    return (toulmin_expectation){ TOULMIN_EXPECT_NO_RESULT, 0, 0 };
}

/* 통과: TOULMIN_OK. 실패: TOULMIN_ERR_INVALID_ARG + errbuf에 사유(NULL 허용).
   경계 의미는 py expectations.py와 일치: >, <=, lo<v<=hi, 결과 0건. */
toulmin_status toulmin_expect_check(const toulmin_eval_result *results, toulmin_expectation e,
                          char *errbuf, size_t errlen) {
    size_t n = results != NULL;

    if (e.kind == TOULMIN_EXPECT_NO_RESULT) {
        if (n == 0) return TOULMIN_OK;
        toulmin__fmt(errbuf, errlen, "expected no results, got %zu", n);
        return TOULMIN_ERR_INVALID_ARG;
    }
    if (n == 0) {
        toulmin__fmt(errbuf, errlen, "expected at least one result");
        return TOULMIN_ERR_INVALID_ARG;
    }

    double v = results->verdict;
    switch (e.kind) {
    case TOULMIN_EXPECT_ABOVE:
        if (v > e.lo) return TOULMIN_OK;
        toulmin__fmt(errbuf, errlen, "expected verdict > %g, got %g", e.lo, v);
        break;
    case TOULMIN_EXPECT_AT_MOST:
        if (v <= e.lo) return TOULMIN_OK;
        toulmin__fmt(errbuf, errlen, "expected verdict <= %g, got %g", e.lo, v);
        break;
    case TOULMIN_EXPECT_BETWEEN:
        if (v > e.lo && v <= e.hi) return TOULMIN_OK;
        toulmin__fmt(errbuf, errlen, "expected %g < verdict <= %g, got %g",
                e.lo, e.hi, v);
        break;
    default:
        toulmin__fmt(errbuf, errlen, "unknown expectation kind %d", (int)e.kind);
        break;
    }
    return TOULMIN_ERR_INVALID_ARG;
}
