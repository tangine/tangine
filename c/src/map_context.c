#define _POSIX_C_SOURCE 200809L   /* strdup — 전 .c 공통 규약 */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

typedef struct toulmin__map_node {
    char *key;                 /* strdup 소유 */
    void *value;               /* 기본 차용. value_dtor 등록 시 Context 소유 */
    struct toulmin__map_node *next;
} toulmin__map_node;

typedef struct toulmin__map_impl {
    toulmin_context *parent;
    toulmin_value *judgments; /* engine-owned, independent of user value ownership */
    toulmin__map_node *head;
    void (*value_dtor)(void *); /* NULL이면 값 차용(기본) */
} toulmin__map_impl;

static void *toulmin__map_get(toulmin_context *self, const char *key) {
    toulmin__map_impl *m = self->impl;
    if (!strcmp(key, "judgments") && m->judgments) return m->judgments;
    for (toulmin__map_node *n = m->head; n; n = n->next)
        if (strcmp(n->key, key) == 0) return n->value;
    return m->parent ? m->parent->get(m->parent, key) : NULL;
}

/* Publish without going through the user-facing setter. Custom contexts
   take ownership of the record map through their existing set callback. */
void toulmin__store_judgments(toulmin_context *ctx, toulmin_value *map) {
    if (ctx->get != toulmin__map_get) {
        ctx->set(ctx, "judgments", map);
        return;
    }
    toulmin__map_impl *m = ctx->impl;
    toulmin_value_release(m->judgments);
    m->judgments = map;
}

static void toulmin__map_set(toulmin_context *self, const char *key, void *value) {
    toulmin__map_impl *m = self->impl;
    if (!strcmp(key, "judgments")) {
        if (m->value_dtor && value && value != toulmin__map_get(self, key)) m->value_dtor(value);
        return;
    }
    for (toulmin__map_node *n = m->head; n; n = n->next) {
        if (strcmp(n->key, key) == 0) {
            if (m->value_dtor && n->value && n->value != value) m->value_dtor(n->value);
            n->value = value;
            return;
        }
    }
    toulmin__map_node *n = malloc(sizeof *n);
    char *k = n ? strdup(key) : NULL;
    if (!n || !k) {                     /* set은 void — 실패 시 무시(문서화). 소유 모드면 값을 놓는다 */
        free(n);
        if (m->value_dtor && value) m->value_dtor(value);
        return;
    }
    n->key = k;
    n->value = value;
    n->next = m->head;
    m->head = n;
}

toulmin_context *toulmin_map_context_create(void) {
    toulmin_context *ctx = calloc(1, sizeof *ctx);
    toulmin__map_impl *m = calloc(1, sizeof *m);
    if (!ctx || !m) { free(ctx); free(m); return NULL; }
    ctx->get = toulmin__map_get;
    ctx->set = toulmin__map_set;
    ctx->impl = m;
    return ctx;
}

toulmin_context *toulmin__child(toulmin_context *parent) {
    toulmin_context *c = toulmin_map_context_create();
    if (c) ((toulmin__map_impl *)c->impl)->parent = parent;
    return c;
}

void toulmin_map_context_set_value_destructor(toulmin_context *ctx, void (*dtor)(void *)) {
    if (!ctx || ctx->get != toulmin__map_get) return;   /* map_context에만 적용 */
    ((toulmin__map_impl *)ctx->impl)->value_dtor = dtor;
}

void toulmin_map_context_destroy(toulmin_context *ctx) {
    if (!ctx) return;
    toulmin__map_impl *m = ctx->impl;
    toulmin__map_node *n = m ? m->head : NULL;
    while (n) {
        toulmin__map_node *next = n->next;
        if (m->value_dtor && n->value) m->value_dtor(n->value);
        free(n->key);
        free(n);
        n = next;
    }
    if (m) toulmin_value_release(m->judgments);
    free(m);
    free(ctx);
}
