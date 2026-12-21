#define _POSIX_C_SOURCE 200809L   /* 전 .c 공통 규약 */

#include "internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool tangine__buf_grow(tangine__buf *b, size_t extra) {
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

void tangine__buf_putn(tangine__buf *b, const char *s, size_t n) {
    if (!tangine__buf_grow(b, n)) return;
    if (n) memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

void tangine__buf_puts(tangine__buf *b, const char *s) {
    tangine__buf_putn(b, s, strlen(s));
}

void tangine__buf_printf(tangine__buf *b, const char *fmt, ...) {
    va_list ap, cp;
    va_start(ap, fmt);
    va_copy(cp, ap);
    int n = vsnprintf(NULL, 0, fmt, cp);
    va_end(cp);
    if (n >= 0 && tangine__buf_grow(b, (size_t)n)) {
        vsnprintf(b->data + b->len, (size_t)n + 1, fmt, ap);
        b->len += (size_t)n;
    }
    va_end(ap);
}

void tangine__buf_json_string(tangine__buf *b, const char *s, size_t n) {
    tangine__buf_putn(b, "\"", 1);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"':  tangine__buf_puts(b, "\\\""); break;
        case '\\': tangine__buf_puts(b, "\\\\"); break;
        case '\n': tangine__buf_puts(b, "\\n"); break;
        case '\r': tangine__buf_puts(b, "\\r"); break;
        case '\t': tangine__buf_puts(b, "\\t"); break;
        default:
            if (c < 0x20) tangine__buf_printf(b, "\\u%04x", c);
            else tangine__buf_putn(b, (const char *)&s[i], 1);
        }
    }
    tangine__buf_putn(b, "\"", 1);
}

void tangine__value_encode(tangine__buf *b, const tangine_value *v) {
    size_t n = 0;
    switch (tangine_value_kind_of(v)) {
    case TANGINE_VALUE_NIL:   tangine__buf_puts(b, "null"); break;
    case TANGINE_VALUE_BOOL:  tangine__buf_puts(b, tangine_value_as_bool(v) ? "true" : "false"); break;
    case TANGINE_VALUE_INT:   tangine__buf_printf(b, "%lld", (long long)tangine_value_as_int(v)); break;
    case TANGINE_VALUE_FLOAT: tangine__buf_printf(b, "%.17g", tangine_value_as_float(v)); break;
    case TANGINE_VALUE_STRING: {
        const char *s = tangine_value_as_string(v, &n);
        tangine__buf_json_string(b, s, n);
        break;
    }
    case TANGINE_VALUE_BYTES: {
        const unsigned char *p = tangine_value_as_bytes(v, &n);
        tangine__buf_puts(b, "{\"$bytes\":\"");
        for (size_t i = 0; i < n; i++) tangine__buf_printf(b, "%02x", p[i]);
        tangine__buf_puts(b, "\"}");
        break;
    }
    case TANGINE_VALUE_TIME:
        tangine__buf_printf(b, "{\"$time\":%lld}", (long long)tangine_value_as_time(v));
        break;
    case TANGINE_VALUE_LIST:
        tangine__buf_puts(b, "[");
        for (size_t i = 0; i < tangine_value_len(v); i++) {
            if (i) tangine__buf_puts(b, ",");
            tangine__value_encode(b, tangine_value_list_at(v, i));
        }
        tangine__buf_puts(b, "]");
        break;
    case TANGINE_VALUE_MAP: {
        /* 키 정렬(json.Marshal과 같이 결정적) */
        size_t len = tangine_value_len(v);
        size_t *idx = len ? malloc(len * sizeof *idx) : NULL;
        if (len && !idx) { b->failed = true; break; }
        for (size_t i = 0; i < len; i++) idx[i] = i;
        for (size_t i = 1; i < len; i++)        /* 삽입 정렬 — 맵은 작다 */
            for (size_t j = i; j > 0 && strcmp(tangine_value_map_key_at(v, idx[j - 1]),
                                              tangine_value_map_key_at(v, idx[j])) > 0; j--) {
                size_t t = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = t;
            }
        tangine__buf_puts(b, "{");
        for (size_t i = 0; i < len; i++) {
            const char *k = tangine_value_map_key_at(v, idx[i]);
            if (i) tangine__buf_puts(b, ",");
            tangine__buf_json_string(b, k, strlen(k));
            tangine__buf_puts(b, ":");
            tangine__value_encode(b, tangine_value_map_value_at(v, idx[i]));
        }
        tangine__buf_puts(b, "}");
        free(idx);
        break;
    }
    case TANGINE_VALUE_REF: {
        const char *const *p = tangine_value_ref_path(v, &n);
        tangine__buf_puts(b, "{\"Path\":[");
        for (size_t i = 0; i < n; i++) {
            if (i) tangine__buf_puts(b, ",");
            tangine__buf_json_string(b, p[i], strlen(p[i]));
        }
        tangine__buf_puts(b, "]}");
        break;
    }
    case TANGINE_VALUE_ERROR: {
        const char *m = tangine_error_message(tangine_value_as_error(v));
        tangine__buf_puts(b, "{\"$error\":");
        tangine__buf_json_string(b, m, strlen(m));
        tangine__buf_puts(b, "}");
        break;
    }
    case TANGINE_VALUE_PTR:
        tangine__buf_printf(b, "{\"$%s\":\"%p\"}", tangine_value_type_name(v), tangine_value_ptr_data(v));
        break;
    default:
        tangine__buf_puts(b, "null");
    }
}
