#define _POSIX_C_SOURCE 200809L   /* strdup — 전 .c 공통 규약 */

#include "internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* r → target defeats 간선을 강도 force로 추가한다(인덱스 기반, 검증은 호출자). */
static toulmin_status toulmin__attacks(toulmin_rule *r, toulmin_rule *target, double force) {
    toulmin_graph *g = r->graph;
    if (!toulmin__defeats_reserve(g, g->n_defeats + 1)) return TOULMIN_ERR_NOMEM;
    toulmin_defeat_edge e;
    e.from_idx = r->idx;
    e.to_idx = target->idx;
    e.force = force;
    g->defeats[g->n_defeats++] = e;
    return TOULMIN_OK;
}

/* r → target defeats 간선을 추가한다(force = 1, 기존 동작). */
toulmin_status toulmin_rule_attacks(toulmin_rule *r, toulmin_rule *target) {
    if (!r || !target || r->graph != target->graph) {
        if (r || target) toulmin__builder_fail((r?r:target)->graph, TOULMIN_ERR_INVALID_ARG, "invalid edge endpoint");
        return TOULMIN_ERR_INVALID_ARG;
    }
    return toulmin__attacks(r, target, 1.0);
}

/* 강도 force ∈ [0,1]의 defeats 간선을 추가한다. NaN·범위 밖이면 간선 없이
   TOULMIN_ERR_INVALID_ARG를 반환하고 빌더 오류를 래치한다(Qualifier 관례 — Go는 panic). */
toulmin_status toulmin_rule_attacks_with_force(toulmin_rule *r, toulmin_rule *target, double force) {
    if (!r || !target || r->graph != target->graph) {
        if (r || target) toulmin__builder_fail((r?r:target)->graph, TOULMIN_ERR_INVALID_ARG, "invalid edge endpoint");
        return TOULMIN_ERR_INVALID_ARG;
    }
    if (isnan(force) || force < 0.0 || force > 1.0) {
        toulmin__builder_fail(r->graph, TOULMIN_ERR_INVALID_ARG,
                         "force must be between 0.0 and 1.0, got %g", force);
        return TOULMIN_ERR_INVALID_ARG;
    }
    return toulmin__attacks(r, target, force);
}

/* r → target supersede 간선을 추가한다(인덱스 기반 — with의 ID 변경에도 재바인딩 불필요).
   r의 a_eff > 0일 때 target이 배제된다(판정은 toulmin__resolve_supersedes). */
toulmin_status toulmin_rule_supersedes(toulmin_rule *r, toulmin_rule *target) {
    if (!r || !target || r->graph != target->graph) {
        if (r || target) toulmin__builder_fail((r?r:target)->graph, TOULMIN_ERR_INVALID_ARG, "invalid edge endpoint");
        return TOULMIN_ERR_INVALID_ARG;
    }
    toulmin_graph *g = r->graph;
    if (!toulmin__supersedes_reserve(g, g->n_supersedes + 1)) return TOULMIN_ERR_NOMEM;
    g->supersedes[g->n_supersedes].from_idx = r->idx;
    g->supersedes[g->n_supersedes].to_idx = target->idx;
    g->supersedes[g->n_supersedes].force = 1.0;   /* 미사용 */
    g->n_supersedes++;
    return TOULMIN_OK;
}

static toulmin_rule *refresh(toulmin_rule *r) {
    toulmin_graph *g = r->graph;
    toulmin_rule_meta *m = &g->rules[r->idx];
    /* ID 재계산 (간선은 인덱스 기반이라 재바인딩 불필요) */
    char *new_id = toulmin__rule_id(g, toulmin__meta_fn(m), m->user_data, m->specs, m->n_specs);
    if (!new_id) { toulmin__builder_fail(g, TOULMIN_ERR_NOMEM, "out of memory"); return r; }
    if (m->list) {
        size_t len = strlen(new_id), cap = len + strlen(m->list) + strlen(m->item) + 64;
        char *id = realloc(new_id, cap);
        if (!id) {
            free(new_id);
            toulmin__builder_fail(g, TOULMIN_ERR_NOMEM, "out of memory");
            return r;
        }
        snprintf(id + len, cap - len, "#%s(%zu:%s,%zu:%s)", m->any ? "Any" : "All",
                 strlen(m->list), m->list, strlen(m->item), m->item);
        new_id = id;
    }
    free(m->name);
    m->name = new_id;
    /* short_name은 옛 name 내부를 가리켰던 비소유 포인터 — free 금지, 재지정만 */
    m->short_name = toulmin__short_name(new_id);
    return r;
}

static toulmin_rule *quantify(toulmin_rule *r, const char *list, const char *item, bool any) {
    if (!r) return NULL;
    toulmin_rule_meta *m = &r->graph->rules[r->idx];
    if (m->list || !list || !*list || !item || !*item || !strcmp(item, "judgments")) {
        toulmin__builder_fail(r->graph, TOULMIN_ERR_INVALID_ARG, "invalid or repeated All/Any");
        return r;
    }
    char *l = strdup(list), *i = strdup(item);
    if (!l || !i) {
        free(l); free(i);
        toulmin__builder_fail(r->graph, TOULMIN_ERR_NOMEM, "out of memory");
        return r;
    }
    m->list = l;
    m->item = i;
    m->any = any;
    return refresh(r);
}

toulmin_rule *toulmin_rule_all(toulmin_rule *r, const char *list, const char *item) {
    return quantify(r, list, item, false);
}

toulmin_rule *toulmin_rule_any(toulmin_rule *r, const char *list, const char *item) {
    return quantify(r, list, item, true);
}

/* spec을 규칙에 부착하고 ID를 재계산한다. 오류는 지연 처리(self 반환). */
toulmin_rule *toulmin_rule_with(toulmin_rule *r, toulmin_spec *spec) {
    if (!r) return r;
    toulmin_graph *g = r->graph;
    if (!spec) {
        toulmin__builder_fail(g, TOULMIN_ERR_INVALID_ARG, "with: spec must not be NULL");
        return r;
    }
    toulmin_status st = spec->validate(spec);
    if (st != TOULMIN_OK) {
        toulmin__builder_fail(g, st, "with: spec \"%s\" invalid", spec->name(spec));
        return r;
    }

    toulmin_rule_meta *m = &g->rules[r->idx];
    if (!toulmin__specs_append(g, m, spec)) return r;   /* NOMEM → builder_fail 내부 기록 */

    return refresh(r);
}

/* qualifier [0,1] 설정. NaN·범위 위반은 지연 처리(self 반환). */
toulmin_rule *toulmin_rule_qualifier(toulmin_rule *r, double q) {
    if (!r) return r;
    if (isnan(q) || q < 0.0 || q > 1.0) {
        toulmin__builder_fail(r->graph, TOULMIN_ERR_INVALID_ARG,
                         "qualifier must be between 0.0 and 1.0, got %g", q);
        return r;
    }
    r->graph->rules[r->idx].qualifier = q;
    return r;
}

/* 현재 규칙의 full ID를 조회한다. r이 NULL이면 NULL. */
const char *toulmin_rule_id(const toulmin_rule *r) {
    if (!r) return NULL;
    return r->graph->rules[r->idx].name;
}

/* Active 발화 핸들러를 등록한다(이벤트는 Active 하나만). 오류 없이 self 반환. */
toulmin_rule *toulmin_rule_run_on(toulmin_rule *r, toulmin_node_handler h, void *user_data) {
    if (!r) return r;
    r->graph->rules[r->idx].run_on      = h;
    r->graph->rules[r->idx].run_on_data = user_data;
    return r;
}

/* 실행 간선(하위 그래프)을 선언한다. sub는 차용. NULL이면 지연 빌더 오류(self 반환). */
toulmin_rule *toulmin_rule_run(toulmin_rule *r, toulmin_graph *sub) {
    if (!r) return r;
    if (!sub) {
        toulmin__builder_fail(r->graph, TOULMIN_ERR_INVALID_ARG,
                         "run requires a non-NULL sub-graph");
        return r;
    }
    r->graph->rules[r->idx].run_graph = sub;
    return r;
}
