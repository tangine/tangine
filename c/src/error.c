#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include <toulmin/toulmin.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* vsnprintf로 새 문자열을 만든다. 실패 시 NULL. */
static char *toulmin__vformat(const char *fmt, va_list ap) {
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

toulmin_error *toulmin_errorf(const char *fmt, ...) {
    toulmin_error *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    va_list ap;
    va_start(ap, fmt);
    e->message = toulmin__vformat(fmt, ap);
    va_end(ap);
    if (!e->message) { free(e); return NULL; }
    return e;
}

toulmin_error *toulmin_error_wrap(toulmin_error *cause, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char *head = toulmin__vformat(fmt, ap);
    va_end(ap);
    toulmin_error *e = calloc(1, sizeof *e);
    if (!head || !e) { free(head); free(e); toulmin_error_free(cause); return NULL; }
    const char *tail = toulmin_error_message(cause);
    size_t n = strlen(head) + 2 + strlen(tail) + 1;
    e->message = malloc(n);
    if (!e->message) { free(head); free(e); toulmin_error_free(cause); return NULL; }
    snprintf(e->message, n, "%s: %s", head, tail);
    free(head);
    e->cause = cause;
    return e;
}

const char *toulmin_error_message(const toulmin_error *e) {
    return (e && e->message) ? e->message : "";
}

toulmin_error *toulmin_error_as(toulmin_error *e, const char *type) {
    for (; e; e = e->cause)
        if (e->type && type && strcmp(e->type, type) == 0) return e;
    return NULL;
}

bool toulmin_error_is(const toulmin_error *e, const toulmin_error *target) {
    for (; e; e = e->cause)
        if (e == target) return true;
    return false;
}

void toulmin_error_free(toulmin_error *e) {
    while (e) {
        toulmin_error *next = e->cause;
        if (e->destroy) e->destroy(e);
        free(e->message);
        free(e);
        e = next;
    }
}
