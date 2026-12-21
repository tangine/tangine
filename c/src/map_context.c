#define _POSIX_C_SOURCE 200809L   /* strdup — 전 .c 공통 규약 */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

typedef struct tangine__map_node {
    char *key;                 /* strdup 소유 */
    void *value;               /* 기본 차용. value_dtor 등록 시 Context 소유 */
    struct tangine__map_node *next;
} tangine__map_node;

typedef struct tangine__map_impl {
    tangine_context *parent;
    tangine_value *judgments; /* engine-owned, independent of user value ownership */
    tangine__map_node *head;
    void (*value_dtor)(void *); /* NULL이면 값 차용(기본) */
} tangine__map_impl;

static void *tangine__map_get(tangine_context *self, const char *key) {
    tangine__map_impl *m = self->impl;
    if (!strcmp(key, "judgments") && m->judgments) return m->judgments;
    for (tangine__map_node *n = m->head; n; n = n->next)
        if (strcmp(n->key, key) == 0) return n->value;
    return m->parent ? m->parent->get(m->parent, key) : NULL;
}

/* Publish without going through the user-facing setter. Custom contexts
   take ownership of the record map through their existing set callback. */
void tangine__store_judgments(tangine_context *ctx, tangine_value *map) {
    if (ctx->get != tangine__map_get) {
        ctx->set(ctx, "judgments", map);
        return;
    }
    tangine__map_impl *m = ctx->impl;
    tangine_value_release(m->judgments);
    m->judgments = map;
}

static void tangine__map_set(tangine_context *self, const char *key, void *value) {
    tangine__map_impl *m = self->impl;
    if (!strcmp(key, "judgments")) {
        if (m->value_dtor && value && value != tangine__map_get(self, key)) m->value_dtor(value);
        return;
    }
    for (tangine__map_node *n = m->head; n; n = n->next) {
        if (strcmp(n->key, key) == 0) {
            if (m->value_dtor && n->value && n->value != value) m->value_dtor(n->value);
            n->value = value;
            return;
        }
    }
    tangine__map_node *n = malloc(sizeof *n);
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

tangine_context *tangine_map_context_create(void) {
    tangine_context *ctx = calloc(1, sizeof *ctx);
    tangine__map_impl *m = calloc(1, sizeof *m);
    if (!ctx || !m) { free(ctx); free(m); return NULL; }
    ctx->get = tangine__map_get;
    ctx->set = tangine__map_set;
    ctx->impl = m;
    return ctx;
}

tangine_context *tangine__child(tangine_context *parent) {
    tangine_context *c = tangine_map_context_create();
    if (c) ((tangine__map_impl *)c->impl)->parent = parent;
    return c;
}

void tangine_map_context_set_value_destructor(tangine_context *ctx, void (*dtor)(void *)) {
    if (!ctx || ctx->get != tangine__map_get) return;   /* map_context에만 적용 */
    ((tangine__map_impl *)ctx->impl)->value_dtor = dtor;
}

void tangine_map_context_destroy(tangine_context *ctx) {
    if (!ctx) return;
    tangine__map_impl *m = ctx->impl;
    tangine__map_node *n = m ? m->head : NULL;
    while (n) {
        tangine__map_node *next = n->next;
        if (m->value_dtor && n->value) m->value_dtor(n->value);
        free(n->key);
        free(n);
        n = next;
    }
    if (m) tangine_value_release(m->judgments);
    free(m);
    free(ctx);
}
