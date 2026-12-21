#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include <tangine/tangine.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* vsnprintf로 새 문자열을 만든다. 실패 시 NULL. */
static char *tangine__vformat(const char *fmt, va_list ap) {
    va_list cp;
    va_copy(cp, ap);
    int n = vsnprintf(NULL, 0, fmt, cp);
    va_end(cp);
    if (n < 0) return NULL;
    char *s = malloc((size_t)n + 1);
    if (!s) return NULL;
    vsnprintf(s, (size_t)n + 1, fmt, ap);
    return s;
}

tangine_error *tangine_errorf(const char *fmt, ...) {
    tangine_error *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    va_list ap;
    va_start(ap, fmt);
    e->message = tangine__vformat(fmt, ap);
    va_end(ap);
    if (!e->message) { free(e); return NULL; }
    return e;
}

tangine_error *tangine_error_wrap(tangine_error *cause, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char *head = tangine__vformat(fmt, ap);
    va_end(ap);
    tangine_error *e = calloc(1, sizeof *e);
    if (!head || !e) { free(head); free(e); tangine_error_free(cause); return NULL; }
    const char *tail = tangine_error_message(cause);
    size_t n = strlen(head) + 2 + strlen(tail) + 1;
    e->message = malloc(n);
    if (!e->message) { free(head); free(e); tangine_error_free(cause); return NULL; }
    snprintf(e->message, n, "%s: %s", head, tail);
    free(head);
    e->cause = cause;
    return e;
}

const char *tangine_error_message(const tangine_error *e) {
    return (e && e->message) ? e->message : "";
}

tangine_error *tangine_error_as(tangine_error *e, const char *type) {
    for (; e; e = e->cause)
        if (e->type && type && strcmp(e->type, type) == 0) return e;
    return NULL;
}

bool tangine_error_is(const tangine_error *e, const tangine_error *target) {
    for (; e; e = e->cause)
        if (e == target) return true;
    return false;
}

void tangine_error_free(tangine_error *e) {
    while (e) {
        tangine_error *next = e->cause;
        if (e->destroy) e->destroy(e);
        free(e->message);
        free(e);
        e = next;
    }
}
