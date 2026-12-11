#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include "internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool toulmin__buf_grow(toulmin__buf *b, size_t extra) {
    if (b->failed) return false;
    if (b->len + extra + 1 <= b->cap) return true;
    size_t nc = b->cap ? b->cap : 32;
    while (nc < b->len + extra + 1) nc *= 2;
    char *g = realloc(b->data, nc);
    if (!g) { b->failed = true; return false; }
    b->data = g;
    b->cap = nc;
    return true;
}

void toulmin__buf_putn(toulmin__buf *b, const char *s, size_t n) {
    if (!toulmin__buf_grow(b, n)) return;
    if (n) memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

void toulmin__buf_puts(toulmin__buf *b, const char *s) {
    toulmin__buf_putn(b, s, strlen(s));
}

void toulmin__buf_printf(toulmin__buf *b, const char *fmt, ...) {
    va_list ap, cp;
    va_start(ap, fmt);
    va_copy(cp, ap);
    int n = vsnprintf(NULL, 0, fmt, cp);
    va_end(cp);
    if (n >= 0 && toulmin__buf_grow(b, (size_t)n)) {
        vsnprintf(b->data + b->len, (size_t)n + 1, fmt, ap);
        b->len += (size_t)n;
    }
    va_end(ap);
}

void toulmin__buf_json_string(toulmin__buf *b, const char *s, size_t n) {
    toulmin__buf_putn(b, "\"", 1);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"':  toulmin__buf_puts(b, "\\\""); break;
        case '\\': toulmin__buf_puts(b, "\\\\"); break;
        case '\n': toulmin__buf_puts(b, "\\n"); break;
        case '\r': toulmin__buf_puts(b, "\\r"); break;
        case '\t': toulmin__buf_puts(b, "\\t"); break;
        default:
            if (c < 0x20) toulmin__buf_printf(b, "\\u%04x", c);
            else toulmin__buf_putn(b, (const char *)&s[i], 1);
        }
    }
    toulmin__buf_putn(b, "\"", 1);
}

void toulmin__value_encode(toulmin__buf *b, const toulmin_value *v) {
    size_t n = 0;
    switch (toulmin_value_kind_of(v)) {
    case TOULMIN_VALUE_NIL:   toulmin__buf_puts(b, "null"); break;
    case TOULMIN_VALUE_BOOL:  toulmin__buf_puts(b, toulmin_value_as_bool(v) ? "true" : "false"); break;
    case TOULMIN_VALUE_INT:   toulmin__buf_printf(b, "%lld", (long long)toulmin_value_as_int(v)); break;
    case TOULMIN_VALUE_FLOAT: toulmin__buf_printf(b, "%.17g", toulmin_value_as_float(v)); break;
    case TOULMIN_VALUE_STRING: {
        const char *s = toulmin_value_as_string(v, &n);
        toulmin__buf_json_string(b, s, n);
        break;
    }
    case TOULMIN_VALUE_BYTES: {
        const unsigned char *p = toulmin_value_as_bytes(v, &n);
        toulmin__buf_puts(b, "{\"$bytes\":\"");
        for (size_t i = 0; i < n; i++) toulmin__buf_printf(b, "%02x", p[i]);
        toulmin__buf_puts(b, "\"}");
        break;
    }
    case TOULMIN_VALUE_TIME:
        toulmin__buf_printf(b, "{\"$time\":%lld}", (long long)toulmin_value_as_time(v));
        break;
    case TOULMIN_VALUE_LIST:
        toulmin__buf_puts(b, "[");
        for (size_t i = 0; i < toulmin_value_len(v); i++) {
            if (i) toulmin__buf_puts(b, ",");
            toulmin__value_encode(b, toulmin_value_list_at(v, i));
        }
        toulmin__buf_puts(b, "]");
        break;
    case TOULMIN_VALUE_MAP: {
        /* 키 정렬(json.Marshal과 같이 결정적) */
        size_t len = toulmin_value_len(v);
        size_t *idx = len ? malloc(len * sizeof *idx) : NULL;
        if (len && !idx) { b->failed = true; break; }
        for (size_t i = 0; i < len; i++) idx[i] = i;
        for (size_t i = 1; i < len; i++)        /* 삽입 정렬 — 맵은 작다 */
            for (size_t j = i; j > 0 && strcmp(toulmin_value_map_key_at(v, idx[j - 1]),
                                              toulmin_value_map_key_at(v, idx[j])) > 0; j--) {
                size_t t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t;
            }
        toulmin__buf_puts(b, "{");
        for (size_t i = 0; i < len; i++) {
            const char *k = toulmin_value_map_key_at(v, idx[i]);
            if (i) toulmin__buf_puts(b, ",");
            toulmin__buf_json_string(b, k, strlen(k));
            toulmin__buf_puts(b, ":");
            toulmin__value_encode(b, toulmin_value_map_value_at(v, idx[i]));
        }
        toulmin__buf_puts(b, "}");
        free(idx);
        break;
    }
    case TOULMIN_VALUE_REF: {
        const char *const *p = toulmin_value_ref_path(v, &n);
        toulmin__buf_puts(b, "{\"Path\":[");
        for (size_t i = 0; i < n; i++) {
            if (i) toulmin__buf_puts(b, ",");
            toulmin__buf_json_string(b, p[i], strlen(p[i]));
        }
        toulmin__buf_puts(b, "]}");
        break;
    }
    case TOULMIN_VALUE_ERROR: {
        const char *m = toulmin_error_message(toulmin_value_as_error(v));
        toulmin__buf_puts(b, "{\"$error\":");
        toulmin__buf_json_string(b, m, strlen(m));
        toulmin__buf_puts(b, "}");
        break;
    }
    case TOULMIN_VALUE_PTR:
        toulmin__buf_printf(b, "{\"$%s\":\"%p\"}", toulmin_value_type_name(v), toulmin_value_ptr_data(v));
        break;
    default:
        toulmin__buf_puts(b, "null");
    }
}
