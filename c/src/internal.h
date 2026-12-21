#ifndef TANGINE_INTERNAL_H
#define TANGINE_INTERNAL_H

#include <tangine/tangine.h>

#include <stdarg.h>
#include <stddef.h>

/* --- 규칙 함수 포인터의 공통 표현 --- */
/* bool 판(tangine_rule_func)과 verdict 판(tangine_verdict_func)을 정체성 키로 함께 다루려고
   범용 함수 포인터로 캐스팅해 둔다(C11 6.3.2.3p8: 함수 포인터 간 변환은 왕복 보존).
   호출은 반드시 원래 타입으로 되돌려서 한다(tangine_rule_meta.fn / .vfn). */
typedef void (*tangine__any_fn)(void);

/* --- 함수 정체성 레지스트리 항목 --- */
/* (fn, user_data) 쌍마다 유일한 ID 문자열을 발급한다.
   C에는 클로저가 없으므로 규칙 정체성 키는 (fn, user_data) 쌍이다. */
typedef struct tangine__func_slot {
    tangine__any_fn   fn;
    void        *user_data;
    char        *id;          /* graph 소유(strdup), tangine_graph_destroy에서 해제 */
} tangine__func_slot;

/* --- 규칙 메타데이터 --- */
/* rules 배열의 각 항목. 사용자에게 반환하는 tangine_rule 핸들은 이 배열의 인덱스만 담는다. */
typedef struct tangine_rule_meta {
    char *list, *item;
    bool any;
    char        *name;        /* full rule id — graph 소유(strdup) */
    const char  *short_name;  /* name 내부를 가리키는 비소유 포인터(tangine__short_name 결과) */
    double       qualifier;   /* 기본 1.0 */
    tangine_strength  strength;
    const char  *role;        /* "rule" | "counter" | "except" — 정적 문자열, free 금지 */
    tangine_spec    **specs;       /* 포인터 차용 배열 (배열 자체는 graph 소유) */
    size_t       n_specs, cap_specs;
    tangine_rule_func fn;          /* bool 규칙 (vfn과 둘 중 하나만 non-NULL) */
    tangine_verdict_func vfn;      /* verdict 규칙 */
    void        *user_data;
    /* Phase 005 Run 엔진: Active 노드 핸들러 + 실행 간선(하위 그래프, 차용). */
    tangine_node_handler run_on;       /* Active 발화 핸들러 (NULL 허용) */
    void           *run_on_data;  /* 핸들러 user_data (클로저 대체) */
    tangine_graph       *run_graph;    /* 실행 간선 하위 그래프 — 차용(호출자 소유) */
} tangine_rule_meta;

/* --- defeats 간선 (인덱스 기반) --- */
/* Go/TS/Py는 이름 문자열로 저장하지만, C 핸들은 안정적 인덱스를 가지므로
   (from_idx, to_idx)로 저장한다. with의 ID 변경 시 재바인딩이 불필요하다. */
typedef struct tangine_defeat_edge {
    size_t from_idx, to_idx;
    bool support;
    double force;             /* 공격 강도 F ∈ [0,1], tangine_rule_attacks는 1 */
} tangine_defeat_edge;

/* --- 사용자 반환 핸들 (개별 malloc, 인덱스만 담음) --- */
struct tangine_rule { tangine_graph *graph; size_t idx; };

/* --- 그래프 내부 구조체 --- */
struct tangine_graph {
    char           *name;

    tangine_rule_meta   *rules;        /* 규칙 메타 배열 */
    size_t          n_rules, cap_rules;

    tangine_rule       **handles;      /* 반환한 tangine_rule* 소유 (개별 malloc) */
    size_t          n_handles, cap_handles;

    tangine_defeat_edge *defeats;      /* defeats 간선 */
    size_t          n_defeats, cap_defeats;

    tangine_defeat_edge *supersedes;   /* supersede 간선 (force 미사용) */
    size_t          n_supersedes, cap_supersedes;

    tangine__func_slot  *funcs;        /* (fn, user_data) → id 선형 레지스트리 */
    size_t          n_funcs;
    size_t          cap_funcs;
    unsigned        func_counter; /* 발급 카운터 — 유일성 보장 */

    tangine_status       builder_err;  /* 지연 빌더 오류 (첫 오류 보존) */
    char            err_msg[256]; /* tangine_graph_last_error 고정 버퍼 */
    void          (*evidence_dtor)(void *); /* 선택적 evidence 소멸자 */
};

/* --- 평가 상태 (인덱스 기반, Go/TS/Py의 name→map 대응) --- */
/* 규칙 인덱스가 안정적이므로 해시맵 대신 인덱스 배열을 쓴다(O(1), 의미 동일). */
typedef struct tangine_eval_state {
    tangine_graph   *g;
    tangine_context *ctx;
    /* 간선(인덱스 기반): attackers[i] = i를 공격하는 노드 인덱스 배열 */
    size_t    **attackers;
    const tangine_defeat_edge ***incoming;
    bool       *has_support;
    size_t     *n_attackers;
    bool       *is_attacker;    /* attacker set: 누군가를 공격하는 노드 */
    double alpha, exponent;
    struct cycle_node *cycles;
    /* 노드별 평가 상태 */
    bool       *ran, *active, *has_verdict;
    double     *verdict;
    double     *rule_verdict;   /* 규칙 함수 자신의 v (ran일 때만 유효) */
    double     *applicability;  /* a_eff (has_verdict일 때만 유효) */
    void      **evidence;
    bool       *excluded;       /* tangine__resolve_supersedes 결과: supersede로 배제된 노드 */
    /* trace 버퍼 (opt.trace 경로 전용, 워런트별 reset). 소멸은 tangine__eval_state_free. */
    tangine_trace_entry *trace;
    size_t          n_trace, cap_trace;
    tangine_status   err;            /* 첫 오류 래치 */
} tangine_eval_state;

/* --- Run 엔진 내부 구조 (Phase 005) --- */

/* tangine_trace 실체: 등록 순서 전 노드 엔트리(소유 배열) + ctx(차용). */
struct tangine_trace {
    tangine_trace_entry *nodes;   /* trace 소유 배열 (문자열/spec/evidence는 차용) */
    size_t          len;
    tangine_context     *ctx;     /* 차용 */
};

/* tangine_run_result 실체: results + trace 일괄 소유(단일 destroy). */
struct tangine_run_result {
    tangine_results *results;   /* 소유. evidence 풀(owned_evidence)도 여기 소속 */
    tangine_trace   *trace;     /* 소유 */
};

tangine_status tangine__prepare(tangine_graph *g, tangine_context *ctx, tangine_eval_option o,
                                tangine_eval_state *es, size_t *out_claim);

/* 실행 합성 순환 감지용 (graph 포인터 identity 키잉) 동적 색칠 집합. */
typedef struct tangine__gcolor     { tangine_graph *g; unsigned char color; } tangine__gcolor;
typedef struct tangine__gcolor_set { tangine__gcolor *items; size_t len, cap; }     tangine__gcolor_set;

/* RunGraph 간선을 DFS로 순회해 실행 합성 순환을 감지한다(최상위 1회, DAG 검증).
   순환 시 TANGINE_ERR_RUN_CYCLE + *cycle_at에 순환 그래프. 할당 실패 시 TANGINE_ERR_NOMEM. */
tangine_status tangine__run_cycle_dfs(tangine_graph *g, tangine__gcolor_set *set,
                            const tangine_graph **cycle_at);
/* 색칠 집합의 items 배열을 해제한다. */
void tangine__gcolor_set_free(tangine__gcolor_set *set);

/* tangine_graph_evaluate/tangine_graph_run 공용 평가 본체. full=true면 미평가 노드까지 tangine__calc으로
   채운다(Go fillAll 대응). 성공 시 *out_res에 results, *es에 (호출자 소유) 평가 상태를
   남긴다 — 호출자가 evidence 이관 후 tangine__eval_state_free. 실패 시 내부에서 es를 정리한다. */
tangine_status tangine__evaluate_internal(tangine_graph *g, tangine_context *ctx, tangine_eval_option o,
                                bool full, tangine_results **out_res, tangine_eval_state *es);

/* n개 노드 슬롯을 가진 trace를 만든다(nodes calloc, ctx 차용). 실패 시 NULL. */
tangine_trace *tangine__trace_create(size_t n, tangine_context *ctx);
/* trace의 nodes 배열과 컨테이너만 해제한다(문자열/spec/evidence는 차용이라 손대지 않음). */
void      tangine__trace_destroy_internal(tangine_trace *t);

/* tangine_eval_state 배열을 구성한다(간선·attacker set 포함). 실패 시 TANGINE_ERR_NOMEM. */
tangine_status tangine__eval_state_init(tangine_eval_state *es, tangine_graph *g, tangine_context *ctx);

/* tangine_eval_state의 배열만 해제한다(evidence 소유권은 results가 담당). */
void tangine__eval_state_free(tangine_eval_state *es);

/* WHITE/GRAY/BLACK DFS로 defeats 그래프 순환을 감지한다.
   순환 시 TANGINE_ERR_CYCLE + *cycle_at에 순환 노드 인덱스. 할당 실패 시 TANGINE_ERR_NOMEM. */
tangine_status tangine__detect_cycle(tangine_eval_state *es, size_t *cycle_at);

/* supersede 간선(from → to)의 순환을 defeats와 독립으로 감지한다.
   순환 시 TANGINE_ERR_CYCLE + *cycle_at에 순환 노드 인덱스. 할당 실패 시 TANGINE_ERR_NOMEM. */
tangine_status tangine__detect_supersede_cycle(const tangine_graph *g, size_t *cycle_at);

/* opt가 NULL이면 기본값 {TANGINE_MATRIX,false,false}, duration=true면 trace를 함의한다. */
tangine_eval_option tangine__resolve_option(const tangine_eval_option *opt);

/* --- tangine_results 컨테이너 헬퍼 (src/results.c) --- */
/* graph의 evidence_dtor를 연결한 빈 결과 컨테이너를 만든다. 실패 시 NULL. */
tangine_context *tangine__child(tangine_context *parent);
tangine_eval_result *tangine__detach_claim(tangine_results *r);
tangine_results *tangine__results_create(tangine_graph *g);

/* 결과 항목을 추가한다. 성장 실패 시 false. */
bool tangine__results_append(tangine_results *r, tangine_eval_result item);

/* dtor 등록 시 이 패스의 evidence를 노드당 1개 결과로 이관한다(소유권 획득). */
void tangine__store_judgments(tangine_context *ctx, tangine_value *map);
tangine_status tangine__record_judgment(tangine_context *ctx, const char *name, const tangine_results *r);
void tangine__results_adopt_evidence(tangine_results *r, tangine_eval_state *es);

/* 평가 실패 시 부분 결과와 이미 생산된 evidence를 정리하고 컨테이너를 해제한다. */
void tangine__results_abandon(tangine_results *r, tangine_eval_state *es);

/* --- 내부 헬퍼 (비공개, tangine__ 접두사) --- */

/* 규칙 메타의 함수 포인터(bool 또는 verdict)를 정체성 키용 범용 포인터로 돌려준다. */
tangine__any_fn tangine__meta_fn(const tangine_rule_meta *m);

/* (fn, user_data) 쌍의 정체성 ID를 조회하거나 새로 발급한다.
   반환 문자열은 graph 소유 — 호출자는 free 금지. 할당 실패 시 NULL. */
const char *tangine__func_id(tangine_graph *g, tangine__any_fn fn, void *user_data);

/* funcID + specs 직렬화로 규칙 ID를 만든다.
   반환 문자열은 새로 할당된 것으로 호출자가 소유(free 책임). 실패 시 NULL. */
char *tangine__rule_id(tangine_graph *g, tangine__any_fn fn, void *user_data,
                  tangine_spec *const *specs, size_t n_specs);

/* full 경로 문자열에서 짧은 이름을 추출한다.
   반환값은 full 내부를 가리키는 포인터(할당 없음) — full보다 오래 살 수 없다. */
const char *tangine__short_name(const char *full);

/* err_msg에 오류 메시지를 포맷 기록한다. builder_err는 건드리지 않는다. */
void tangine__set_error(tangine_graph *g, tangine_status st, const char *fmt, ...);

/* CLOCK_MONOTONIC 기반 ms 단위 단조 시계 (TS performance.now() 대응). */
double tangine__now_ms(void);

/* buf가 NULL이거나 len==0이면 아무것도 안 함. 아니면 vsnprintf로 포맷. */
void tangine__fmt(char *buf, size_t len, const char *fmt, ...);

/* 지연 빌더 오류: err_msg에 세부 원인을 포맷하고, builder_err가 TANGINE_OK일 때만
   TANGINE_ERR_BUILDER로 래치한다(첫 오류 보존). st는 메시지용 세부 코드일 뿐. */
void tangine__builder_fail(tangine_graph *g, tangine_status st, const char *fmt, ...);

/* 배열 성장 헬퍼. 실패 시 false 반환 + tangine__set_error(NOMEM) 기록. */
bool tangine__rules_reserve(tangine_graph *g, size_t need);
bool tangine__handles_append(tangine_graph *g, tangine_rule *r);
bool tangine__specs_append(tangine_graph *g, tangine_rule_meta *m, tangine_spec *spec);
bool tangine__defeats_reserve(tangine_graph *g, size_t need);
bool tangine__supersedes_reserve(tangine_graph *g, size_t need);

/* --- 함수 계약 API 내부 헬퍼 --- */

/* 늘어나는 문자열 버퍼. 할당 실패는 failed에 래치하고 이후 쓰기를 무시한다. data는 NUL 종료. */
typedef struct tangine__buf { char *data; size_t len, cap; bool failed; } tangine__buf;
void tangine__buf_putn(tangine__buf *b, const char *s, size_t n);
void tangine__buf_puts(tangine__buf *b, const char *s);
void tangine__buf_printf(tangine__buf *b, const char *fmt, ...);
/* JSON 문자열 리터럴(따옴표 포함)로 쓴다. */
void tangine__buf_json_string(tangine__buf *b, const char *s, size_t n);
/* 값을 결정적 JSON 비슷한 꼴로 쓴다(규칙 ID용). */
void tangine__value_encode(tangine__buf *b, const tangine_value *v);

/* 맵 얕은 복사(자식 retain). 실패 시 NULL. */
tangine_value *tangine__value_map_copy(const tangine_value *m);

/* InSpec/OutSpec 읽기 전용 보기. 종류가 다르면 NULL. */
typedef struct tangine__io_view {
    const char         *name;
    const char *const  *path;
    size_t              n_path;
    tangine_value      *value;
} tangine__io_view;
const tangine__io_view *tangine__in_view(const tangine_spec *s, tangine__io_view *view);
const tangine__io_view *tangine__out_view(const tangine_spec *s, tangine__io_view *view);

/* scanRuleDoFuncs: dir의 .c(test_ 제외)에서 static이 아닌 rule/do 서명 함수 이름(정렬, 각각 free + 배열 free). */
tangine_error *tangine__scan_rule_do_funcs(const char *dir, char ***out_names, size_t *out_n);
/* Go 식별자 → snake_case(약어 덩어리 유지). 호출자 free. */
char *tangine__snake(const char *name);
/* isTypeExpr(parser.ParseExpr(s)) 대응: s가 Go 형 식이면 true. */
bool tangine__is_type_expr(const char *s);
/* validateParam(section, {name, type}). */
tangine_error *tangine__validate_param(const char *section, const char *name, const char *type);

#endif /* TANGINE_INTERNAL_H */
