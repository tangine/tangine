#ifndef TOULMIN_H
#define TOULMIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* 라이브러리 버전 (SemVer 문자열) */
#define TOULMIN_VERSION "0.10.0"

#ifdef __cplusplus
extern "C" {
#endif

/* --- 상태 코드 (예외 대체) --- */
typedef enum toulmin_status {
    TOULMIN_OK = 0,
    TOULMIN_ERR_INVALID_ARG = 1,   /* NULL/범위 위반 인자 */
    TOULMIN_ERR_DUPLICATE   = 2,   /* 중복 규칙 등록 */
    TOULMIN_ERR_CYCLE       = 3,   /* defeats 그래프 순환 또는 supersede 간선 순환 */
    TOULMIN_ERR_RULE        = 4,   /* 규칙 함수가 실패 반환 */
    TOULMIN_ERR_BUILDER     = 5,   /* 빌더 체인 중 지연 기록된 오류 */
    TOULMIN_ERR_HANDLER     = 6,   /* RunOn 핸들러 실패 (Phase 005) */
    TOULMIN_ERR_RUN_CYCLE   = 7,   /* 실행 합성 순환 (Phase 005) */
    TOULMIN_ERR_RUN_DEPTH   = 8,   /* 실행 깊이 초과 (Phase 005) */
    TOULMIN_ERR_NOMEM       = 9    /* 메모리 할당 실패 */
} toulmin_status;

/* --- Context: Go interface → vtable 구조체 --- */
typedef struct toulmin_context toulmin_context;
struct toulmin_context {
    void *(*get)(toulmin_context *self, const char *key); /* 없으면 NULL */
    void  (*set)(toulmin_context *self, const char *key, void *value);
    void  *impl; /* 구현체 내부 상태 */
};

/* "judgments" is reserved for a toulmin_value map, owned by the context.
   Custom contexts must take ownership on set and release on replacement.
   Successful evaluation of a named graph writes {verdict, results} under
   that name. Evidence is retained when the graph uses toulmin_value_release.
   Opaque raw evidence is represented as nil. */
/* 기본 구현: 연결 리스트 기반 맵 (규칙 수십 개 규모엔 충분) */
toulmin_context *toulmin_map_context_create(void);
void        toulmin_map_context_destroy(toulmin_context *ctx);

/* --- Spec: Go interface → vtable 구조체 --- */
typedef struct toulmin_spec toulmin_spec;
struct toulmin_spec {
    const char *(*name)(const toulmin_spec *self);
    toulmin_status   (*validate)(const toulmin_spec *self);
    /* 규칙 ID 조합용 정체성 문자열 (Python json.dumps(__dict__) 대응).
       NULL 허용 — NULL이면 name() 결과를 사용 */
    const char *(*id)(const toulmin_spec *self);
    void *data;
};

toulmin_spec *toulmin_find_spec(toulmin_spec *const *specs, size_t n_specs, const char *name);

/* --- RuleFunc: 클로저 부재 → 함수 포인터 + user_data --- */
/* bool 규칙 함수(옛 시그니처, 그대로 지원). *out_activated가 true면 verdict +1,
   false면 -1로 바뀐다 — bool 그래프의 판정값은 이전과 같다(Except가 공격하는 경우만 다름). */
typedef toulmin_status (*toulmin_rule_func)(
    toulmin_context *ctx,
    toulmin_spec *const *specs, size_t n_specs,
    void *user_data,
    bool  *out_activated,
    void **out_evidence);   /* NULL 가능. 소유권은 아래 규약 */

/* verdict 규칙 함수: 규칙이 얼마나 해당하는지 *out_verdict ∈ [-1, +1]로 낸다.
   +1 = 완전히 해당, 0 = 반쯤 해당, -1 = 해당 없음.
   주의: 해당 없음은 0이 아니라 -1이다. 0은 '반쯤 해당'이다(엔진은 이 실수를 검출하지 못한다).
   NaN이나 범위 밖 값은 평가 오류(TOULMIN_ERR_RULE)다. v == -1이고 지지 간선이 없으면 공격자를
   평가하지 않는다. 양의 지지 강도는 비활성 규칙도 활성화한다. */
typedef toulmin_status (*toulmin_verdict_func)(
    toulmin_context *ctx,
    toulmin_spec *const *specs, size_t n_specs,
    void *user_data,
    double *out_verdict,
    void  **out_evidence);  /* NULL 가능. 소유권은 아래 규약 */

/* --- Enums --- */
typedef enum toulmin_strength {
    TOULMIN_DEFEASIBLE = 0,
    TOULMIN_STRICT     = 1,
    TOULMIN_DEFEATER   = 2
} toulmin_strength;

typedef enum toulmin_eval_method { TOULMIN_MATRIX = 0, TOULMIN_RECURSIVE = 1 } toulmin_eval_method;

/* --- Options --- */
typedef struct toulmin_eval_option {
    toulmin_eval_method method;
    bool trace;
    bool duration;
    double alpha, n; /* Positive finite values. Zero selects 1 independently. */
    double retention; /* Fraction of previous verdict retained during a tick. */
} toulmin_eval_option; /* evaluate/run에 NULL 전달 시 {TOULMIN_MATRIX, false, false, 0, 0, 0} */

/* --- Trace --- */
typedef struct toulmin_trace_entry {
    const char *name;        /* = Claim (short name, graph 소유 문자열) */
    const char *role;        /* "rule" | "counter" | "except" (정적 문자열) */
    bool        activated;
    double      qualifier;
    double      verdict;     /* 노드 우세/패배 판별용 */
    void       *evidence;
    toulmin_context *ground;      /* ctx 그대로 (모든 entry 동일 포인터) */
    toulmin_spec *const *specs;   /* = Backing (graph 보관 배열 차용) */
    size_t      n_specs;
    double      duration_ms; /* duration=false면 0.0 */
    double      rule_verdict;/* 규칙 함수 자신의 v ∈ [-1,1] (bool 규칙은 ±1). 실행 안 된 노드는 -1.
                                activated == (rule_verdict > -1). 0.2.0에서 끝에 추가 */
    bool        excluded;    /* 크리스프 배제: 이 노드를 supersede하는 규칙 중 하나라도
                                a_eff > 0. 보고 전용(verdict 불변). 0.3.0에서 끝에 추가 */
} toulmin_trace_entry;

/* --- Results --- */
typedef struct toulmin_eval_result {
    const char     *name;    /* short name (graph 소유 문자열) */
    double          verdict;
    void           *evidence;
    toulmin_trace_entry *trace;   /* opt.trace=true일 때만, 아니면 NULL */
    size_t          n_trace;
    double          applicability; /* 유효 적용도 a_eff ∈ [0,1]: G·(alpha·(1+v)/2 + S)/(alpha + S) */
} toulmin_eval_result;

typedef struct toulmin_results toulmin_results; /* opaque 컨테이너 */
const toulmin_eval_result *toulmin_results_items(const toulmin_results *r, size_t *out_len);
void                  toulmin_results_destroy(toulmin_results *r);

/* --- Graph / Rule (Phase 002에서 API 확정) --- */
typedef struct toulmin_graph toulmin_graph;
typedef struct toulmin_rule  toulmin_rule;

/* graph 생성/해제 */
toulmin_graph *toulmin_graph_create(const char *name);
void      toulmin_graph_destroy(toulmin_graph *g);

/* 등록: 실패(NULL 인자/메모리) 시 NULL 반환 + last_error 기록 */
toulmin_rule *toulmin_graph_rule(toulmin_graph *g, toulmin_rule_func fn, void *user_data);
toulmin_rule *toulmin_graph_counter(toulmin_graph *g, toulmin_rule_func fn, void *user_data);
toulmin_rule *toulmin_graph_except(toulmin_graph *g, toulmin_rule_func fn, void *user_data);

/* verdict 규칙 등록(0.2.0). 역할·실패 규약은 위 bool 판과 같다. */
toulmin_rule *toulmin_graph_rule_verdict(toulmin_graph *g, toulmin_verdict_func fn, void *user_data);
toulmin_rule *toulmin_graph_counter_verdict(toulmin_graph *g, toulmin_verdict_func fn, void *user_data);
toulmin_rule *toulmin_graph_except_verdict(toulmin_graph *g, toulmin_verdict_func fn, void *user_data);

/* 빌더: attacks는 상태 코드 반환, with/qualifier는 self 반환(오류 지연) */
toulmin_status   toulmin_rule_attacks(toulmin_rule *r, toulmin_rule *target);           /* force = 1 */
/* 공격 강도 force ∈ [0,1]을 준 간선(0.2.0). force는 반박 분모 항과 예외 게이트 양쪽에 곱해진다.
   NaN·범위 밖이면 TOULMIN_ERR_INVALID_ARG를 반환하고, 빌더 오류도 래치해 이후 evaluate/run이
   TOULMIN_ERR_BUILDER로 실패한다(Qualifier 관례, Go는 panic). 간선은 추가되지 않는다. */
toulmin_status   toulmin_rule_attacks_with_force(toulmin_rule *r, toulmin_rule *target, double force);
toulmin_status   toulmin_rule_supports(toulmin_rule *r, toulmin_rule *target);
toulmin_status   toulmin_rule_supports_with_force(toulmin_rule *r, toulmin_rule *target, double force);
/* Absolute force bounds: floor 0..base, ceiling base..2. Pass 0 and 2 for defaults. */
toulmin_status toulmin_rule_weaken(toulmin_rule *, toulmin_rule *, double rate, double recovery, double floor);
toulmin_status toulmin_rule_strengthen(toulmin_rule *, toulmin_rule *, double rate, double recovery, double ceiling);
typedef struct { toulmin_graph *graph; toulmin_eval_option options; } toulmin_tick_case;
/* Stop verdicts in declaration order. Evidence and next forces belong to ctx. */
toulmin_status toulmin_tick(toulmin_context *, const toulmin_tick_case *, size_t, const toulmin_tick_case *, size_t, double *);
/* r → target supersede 간선(0.3.0): r의 적용도 a_eff > 0이면 target을 집계에서 크리스프하게
   배제한다(toulmin_trace_entry.excluded). a_eff = (v+1)/2 · Π_예외 (1 − F·(v_j+1)/2) — 예외 게이트는
   반영하고 반박(counter)은 반영하지 않으며, Strict는 a_eff = (v+1)/2다. 예외가 r을 완전히
   막으면 배제도 풀린다. 평형식 계산에는 들어가지 않는다. supersede 간선 순환은
   evaluate/run에서 TOULMIN_ERR_CYCLE("supersede cycle detected at ..."). */
toulmin_status   toulmin_rule_supersedes(toulmin_rule *r, toulmin_rule *target);
/* list must reference a toulmin_value list. Each call sees a child map with
   item bound to the element (writes local, values borrowed). The evidence
   is a borrowed const toulmin_results*, owned by the enclosing results. */
toulmin_rule *toulmin_rule_all(toulmin_rule *r, const char *list, const char *item);
toulmin_rule *toulmin_rule_any(toulmin_rule *r, const char *list, const char *item);
toulmin_rule    *toulmin_rule_with(toulmin_rule *r, toulmin_spec *spec);
toulmin_rule    *toulmin_rule_qualifier(toulmin_rule *r, double q);   /* NaN·[0,1] 밖은 지연 빌더 오류 */
const char *toulmin_rule_id(const toulmin_rule *r);   /* 현재 규칙 ID 조회 */

/* 마지막 오류 메시지 (graph 소유 버퍼, 다음 오류 시 덮어씀) */
const char *toulmin_graph_last_error(const toulmin_graph *g);

/* evidence 소멸자 등록 (선택). 등록 시 결과 객체 해제 때 evidence마다 1회 호출 */
void toulmin_graph_set_evidence_destructor(toulmin_graph *g, void (*dtor)(void *));

/* 그래프를 평가한다(shunting). opt=NULL이면 기본 {TOULMIN_MATRIX,false,false,0,0}.
     S, A = 지지와 반박 각각의 Σ F·max(0,v_j)^n, G = Π_예외 (1 − F·max(0,v_j))
     verdict = q·G·(1 + (alpha·v + S − A)/(alpha + S + A)) − 1
   예외(Except) 여부는 공격자 노드의 strength(TOULMIN_DEFEATER) 또는 등록 role("except")로 판정한다.
   규칙 함수가 실패(TOULMIN_OK 외)하거나 범위 밖·NaN verdict를 내면 TOULMIN_ERR_RULE.
   성공: TOULMIN_OK + *out에 단일 결론 (호출자가 toulmin_eval_result_destroy, graph보다 먼저 해제).
   실패: toulmin_status 반환 + toulmin_graph_last_error(g)에 메시지, *out은 NULL. */
toulmin_status toulmin_graph_evaluate(toulmin_graph *g, toulmin_context *ctx,
                            const toulmin_eval_option *opt, toulmin_eval_result **out);
toulmin_status toulmin_graph_evaluate_trace(toulmin_graph *g, toulmin_context *ctx,
                            const toulmin_eval_option *opt, toulmin_eval_result **out);
void toulmin_eval_result_destroy(toulmin_eval_result *claim);

/* --- Run 엔진 (Phase 005) --- */

/* Trace: 한 Run의 읽기 전용 뷰 — 등록 순서 전 노드 엔트리 + 이 Run의 ctx.
   (Go []TraceEntry + Trace, Py Trace 클래스 대응) */
typedef struct toulmin_trace toulmin_trace;   /* opaque */
const toulmin_trace_entry *toulmin_trace_all(const toulmin_trace *t, size_t *out_len); /* 등록 순서 전 노드 */
const toulmin_trace_entry *toulmin_trace_get(const toulmin_trace *t, const char *name); /* short name, 없으면 NULL */
toulmin_context           *toulmin_trace_ctx(const toulmin_trace *t);

/* NodeHandler: 클로저 부재 → 함수 포인터 + user_data. Active 노드에서 발화한다.
   self는 발화 노드의 entry, trace는 전 노드 읽기 전용 뷰. ctx는 별도 인자가 아니라
   toulmin_trace_ctx(trace)로 접근한다(Go func(self TraceEntry, t Trace) error와 동형).
   TOULMIN_OK 외를 반환하면 Run이 TOULMIN_ERR_HANDLER로 중단된다. */
typedef toulmin_status (*toulmin_node_handler)(
    const toulmin_trace_entry *self,
    const toulmin_trace       *trace,
    void                 *user_data);

/* 빌더 (체이닝): Active 발화 핸들러 등록 / 실행 간선(하위 그래프) 선언.
   sub는 차용 — 소유·수명은 호출자 책임이며 부모 graph destroy가 sub를 해제하지 않는다.
   sub == NULL이면 지연 빌더 오류. */
toulmin_rule *toulmin_rule_run_on(toulmin_rule *r, toulmin_node_handler h, void *user_data);
toulmin_rule *toulmin_rule_run(toulmin_rule *r, toulmin_graph *sub);

/* RunResult: 한 Run의 results + trace를 일괄 소유한다(단일 destroy로 함께 해제). */
typedef struct toulmin_run_result toulmin_run_result;   /* opaque */
const toulmin_results *toulmin_run_result_results(const toulmin_run_result *rr);
const toulmin_trace   *toulmin_run_result_trace(const toulmin_run_result *rr);
void              toulmin_run_result_destroy(toulmin_run_result *rr);

/* 그래프를 Run한다: full pass 평가 → 전 노드 평면 trace 조립 → 등록 순서로 Active
   (activated(규칙 v > -1) && verdict > 0) 노드만 (a) 핸들러 → (b) 하위 그래프 순으로 디스패치.
   opt.trace/opt.duration은 내부에서 강제 off. 하위 그래프 verdict는 격리(즉시 폐기)된다.
   성공: TOULMIN_OK + *out. 핸들러/하위 Run 오류 시에도 *out은 부분 결과로 유효할 수 있으니
   *out이 NULL이 아니면 항상 toulmin_run_result_destroy로 해제한다. 순환/깊이/빌더 오류 등
   디스패치 이전 실패 시 *out은 NULL. */
toulmin_status toulmin_graph_run(toulmin_graph *g, toulmin_context *ctx,
                       const toulmin_eval_option *opt, toulmin_run_result **out);

/* --- 테스트 헬퍼: 기대값 (클로저 대체 값 구조체) --- */
typedef enum toulmin_expect_kind {
    TOULMIN_EXPECT_ABOVE,     /* verdict > lo */
    TOULMIN_EXPECT_AT_MOST,   /* verdict <= lo */
    TOULMIN_EXPECT_BETWEEN,   /* lo < verdict <= hi */
    TOULMIN_EXPECT_NO_RESULT  /* 결과 0건 */
} toulmin_expect_kind;

typedef struct toulmin_expectation {
    toulmin_expect_kind kind;
    double lo, hi;
} toulmin_expectation;

toulmin_expectation toulmin_verdict_above(double v);
toulmin_expectation toulmin_verdict_at_most(double v);
toulmin_expectation toulmin_verdict_between(double lo, double hi);
toulmin_expectation toulmin_no_result(void);

/* 첫 결과의 verdict를 기대값에 대조한다.
   통과: TOULMIN_OK. 실패: TOULMIN_ERR_INVALID_ARG + errbuf에 사유(errbuf NULL 허용). */
toulmin_status toulmin_expect_check(const toulmin_eval_result *results, toulmin_expectation e,
                          char *errbuf, size_t errlen);

/* --- 테스트 헬퍼: 테이블 주도 케이스 --- */
typedef struct toulmin_test_case {
    const char           *name;
    toulmin_context           *ctx;    /* NULL이면 케이스마다 임시 map_context 생성/해제 */
    const toulmin_eval_option *opt;    /* NULL이면 기본 옵션 */
    toulmin_expectation        expect;
} toulmin_test_case;

/* 케이스를 순서대로 실행, 첫 실패에서 중단.
   반환 코드 + errbuf에 "[케이스명] 사유"(errbuf NULL 허용). */
toulmin_status toulmin_run_cases(toulmin_graph *g, const toulmin_test_case *cases, size_t n,
                       char *errbuf, size_t errlen);

/* ===================================================================== */
/* --- 함수 계약 API (Go InSpec/OutSpec/CtxRef/Arg/OptArg/Specs.Get·Set,  */
/*     Registry/FuncEntry/Usage/ParseUsage, StringListSpec, Fact)        */
/* ===================================================================== */

/* --- 오류: Go error 대응 ---
   일반 오류는 type == NULL. 다른 오류 형은 이 구조체를 첫 멤버로 품고 type에 정적 형 태그를,
   destroy에 추가 필드 해제 함수를 둔다(errors.As는 toulmin_error_as로 type 태그를 비교한다).
   소유: 만든 쪽이 돌려주면 받은 쪽(호출자)이 toulmin_error_free로 해제한다. */
typedef struct toulmin_error toulmin_error;
struct toulmin_error {
    const char    *type;                     /* 형 태그(정적 문자열). 일반 오류는 NULL */
    char          *message;                  /* Error() — 소유 */
    toulmin_error *cause;                    /* Unwrap() — 소유, NULL 가능 */
    void         (*destroy)(toulmin_error *self); /* 추가 필드 해제(구조체 자체는 free하지 않음). NULL 가능 */
};

/* fmt.Errorf 대응(%w 없음). 할당 실패 시 NULL. */
toulmin_error *toulmin_errorf(const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
/* fmt.Errorf("…: %w", cause) 대응: message = 포맷 결과 + ": " + cause 메시지, cause는 가져간다. */
toulmin_error *toulmin_error_wrap(toulmin_error *cause, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;
/* err.Error(). e == NULL이면 "". */
const char    *toulmin_error_message(const toulmin_error *e);
/* errors.As: e부터 cause 사슬을 따라 type 태그가 같은 첫 오류(차용). 없으면 NULL. */
toulmin_error *toulmin_error_as(toulmin_error *e, const char *type);
/* errors.Is: e부터 cause 사슬에 target(포인터 동일)이 있으면 true. */
bool           toulmin_error_is(const toulmin_error *e, const toulmin_error *target);
/* 오류와 cause 사슬 전체를 해제한다. NULL 안전. */
void           toulmin_error_free(toulmin_error *e);

/* --- 값: Go any 대응 (참조 계수, 만든 뒤 불변) ---
   NULL 포인터와 TOULMIN_VALUE_NIL 값은 모두 Go nil이다. Context에 nil을 넣을 때는
   toulmin_value_nil()을 쓴다(Context get의 NULL은 "키 없음"이다).
   소유: 생성·조회 함수가 돌려주는 값은 호출자가 한 참조를 갖고 toulmin_value_release로 놓는다.
   "가져간다(steal)"고 적힌 인자는 호출자의 참조를 넘겨받는다. _at/_get으로 끝나는 접근자는 차용이다. */
typedef enum toulmin_value_kind {
    TOULMIN_VALUE_NIL = 0,
    TOULMIN_VALUE_BOOL,
    TOULMIN_VALUE_INT,      /* int64 */
    TOULMIN_VALUE_FLOAT,    /* float64 */
    TOULMIN_VALUE_STRING,   /* UTF-8, 길이 보존(NUL 포함 가능) */
    TOULMIN_VALUE_BYTES,    /* []byte */
    TOULMIN_VALUE_TIME,     /* time.Time — 유닉스 나노초(UTC) */
    TOULMIN_VALUE_LIST,     /* []any, []string 등 슬라이스 */
    TOULMIN_VALUE_MAP,      /* map[string]any (삽입 순서 보존, 키 유일) */
    TOULMIN_VALUE_REF,      /* toulmin.CtxRef{Path} */
    TOULMIN_VALUE_ERROR,    /* error 값(근거 등) */
    TOULMIN_VALUE_PTR,      /* 그 밖의 Go 형(구조체 포인터, 인터페이스 구현): 형 태그 + 데이터 */
    TOULMIN_VALUE_ANY       /* toulmin_arg의 want 전용: 형 검사 없음(Arg[any]) */
} toulmin_value_kind;

typedef struct toulmin_value toulmin_value; /* opaque */

toulmin_value *toulmin_value_nil(void);                       /* 정적 싱글턴(release해도 무해) */
toulmin_value *toulmin_value_bool(bool b);
toulmin_value *toulmin_value_int(int64_t i);
toulmin_value *toulmin_value_float(double f);
toulmin_value *toulmin_value_string(const char *s);           /* s == NULL이면 "" */
toulmin_value *toulmin_value_string_n(const char *s, size_t n);
toulmin_value *toulmin_value_bytes(const void *p, size_t n);
toulmin_value *toulmin_value_time(int64_t unix_nano);
toulmin_value *toulmin_value_list(void);                      /* 빈 목록 */
toulmin_value *toulmin_value_map(void);                       /* 빈 맵 */
toulmin_value *toulmin_value_ref(const char *const *path, size_t n);  /* CtxRef */
toulmin_value *toulmin_value_error(toulmin_error *e);         /* e를 가져간다 */
/* 형 태그 type(정적 문자열, 예 "approve.Budget")과 데이터. 마지막 참조가 놓일 때 dtor(data)(NULL 가능). */
toulmin_value *toulmin_value_ptr(const char *type, void *data, void (*dtor)(void *));

/* 조립: 막 만든(참조 1개) 목록·맵에만 쓴다. item/v는 가져간다(NULL = nil). 실패 시 TOULMIN_ERR_NOMEM. */
toulmin_status toulmin_value_list_append(toulmin_value *list, toulmin_value *item);
toulmin_status toulmin_value_map_set(toulmin_value *map, const char *key, toulmin_value *v);

toulmin_value *toulmin_value_retain(toulmin_value *v);        /* NULL 안전, v를 돌려준다 */
void           toulmin_value_release(void *v);                /* NULL 안전. evidence·Context 값 소멸자로 그대로 쓴다 */

toulmin_value_kind toulmin_value_kind_of(const toulmin_value *v); /* NULL은 NIL */
bool           toulmin_value_is_nil(const toulmin_value *v);
bool           toulmin_value_as_bool(const toulmin_value *v);
int64_t        toulmin_value_as_int(const toulmin_value *v);
double         toulmin_value_as_float(const toulmin_value *v);
const char    *toulmin_value_as_string(const toulmin_value *v, size_t *out_len); /* 차용, NUL 종료. 문자열이 아니면 NULL */
const void    *toulmin_value_as_bytes(const toulmin_value *v, size_t *out_len);  /* 차용 */
int64_t        toulmin_value_as_time(const toulmin_value *v);
size_t         toulmin_value_len(const toulmin_value *v);     /* 목록·맵 길이, 문자열·바이트 길이, 그 밖 0 */
toulmin_value *toulmin_value_list_at(const toulmin_value *list, size_t i);        /* 차용 */
const char    *toulmin_value_map_key_at(const toulmin_value *map, size_t i);      /* 차용 */
toulmin_value *toulmin_value_map_value_at(const toulmin_value *map, size_t i);    /* 차용 */
/* 맵 조회(차용). 키가 없으면 false. *out은 NULL 가능 */
bool           toulmin_value_map_get(const toulmin_value *map, const char *key, toulmin_value **out);
const char *const *toulmin_value_ref_path(const toulmin_value *ref, size_t *out_n); /* 차용 */
toulmin_error *toulmin_value_as_error(const toulmin_value *v);                    /* 차용 */
const char    *toulmin_value_ptr_type(const toulmin_value *v);                    /* PTR이 아니면 NULL */
void          *toulmin_value_ptr_data(const toulmin_value *v);                    /* 차용 */
/* Go %T 꼴 형 이름(정적 또는 v 소유 문자열): "<nil>", "bool", "int64", "float64", "string",
   "[]uint8", "time.Time", "[]interface {}", "map[string]interface {}", "toulmin.CtxRef", "error", PTR은 태그 */
const char    *toulmin_value_type_name(const toulmin_value *v);

/* --- 값을 Context에 소유시키기 ---
   등록하면 map_context가 set으로 받은 값을 소유한다: 다른 값으로 덮어쓸 때와
   toulmin_map_context_destroy 때 값마다 dtor를 부른다. toulmin_value를 담을 때는
   toulmin_value_release를 넘긴다(toulmin_graph_set_evidence_destructor와 같은 꼴). */
void toulmin_map_context_set_value_destructor(toulmin_context *ctx, void (*dtor)(void *));

/* --- Spec: InSpec / OutSpec / StringListSpec ---
   만든 spec은 호출자가 소유하고 toulmin_spec_free로 해제한다(graph·specs 배열은 차용).
   path는 복사한다. value는 가져간다(NULL = nil 리터럴). */
toulmin_spec *toulmin_in_spec_value(const char *name, toulmin_value *value);
toulmin_spec *toulmin_in_spec_path(const char *name, const char *const *path, size_t n_path);
toulmin_spec *toulmin_out_spec(const char *name, const char *const *path, size_t n_path);
toulmin_spec *toulmin_new_string_list_spec(const char *name, const char *const *items, size_t n);
/* StringList(): 차용 배열. StringListSpec이 아니면 NULL. */
const char *const *toulmin_string_list_spec_items(const toulmin_spec *s, size_t *out_n);
/* InSpec이면 이름, 아니면 NULL / OutSpec이면 이름, 아니면 NULL */
const char   *toulmin_in_spec_name(const toulmin_spec *s);
const char   *toulmin_out_spec_name(const toulmin_spec *s);
/* Validate()의 오류 메시지판. 문제없으면 NULL. */
toulmin_error *toulmin_spec_validate_error(const toulmin_spec *s);
/* 위 생성자로 만든 spec만 해제한다(그 밖 spec은 아무것도 하지 않음). NULL 안전. */
void          toulmin_spec_free(toulmin_spec *s);

/* --- 입력 읽기 ---
   toulmin_arg: Arg[T]. 빠짐·없는 경로·풀리지 않은 CtxRef·nil은 오류다. want가 TOULMIN_VALUE_ANY가
   아니면 형이 다를 때 "want X, got Y" 오류다. 성공 시 *out에 참조 하나(호출자 release).
   toulmin_opt_arg: OptArg[T]. 빠지거나 nil이면 *out = NULL(영값)에 오류 없음.
   toulmin_specs_get: Specs.Get. 없으면 false + *out = NULL. 있으면 true + *out(NULL = nil). */
toulmin_error *toulmin_arg(toulmin_context *ctx, toulmin_spec *const *specs, size_t n_specs,
                           const char *name, toulmin_value_kind want, toulmin_value **out);
toulmin_error *toulmin_opt_arg(toulmin_context *ctx, toulmin_spec *const *specs, size_t n_specs,
                               const char *name, toulmin_value_kind want, toulmin_value **out);
bool           toulmin_specs_get(toulmin_context *ctx, toulmin_spec *const *specs, size_t n_specs,
                                 const char *name, toulmin_value **out);
/* Specs.Set: 이름이 같은 OutSpec의 경로에 v를 쓴다(v는 가져간다). 선언되지 않은 출력은 아무것도 하지 않는다.
   ctx는 toulmin_value_release를 값 소멸자로 등록한 map_context여야 값이 새지 않는다. */
toulmin_error *toulmin_specs_set(toulmin_context *ctx, toulmin_spec *const *specs, size_t n_specs,
                                 const char *name, toulmin_value *v);
/* --- Fact: 규칙 근거 {Where, Expected, Actual} (세 값은 가져간다) --- */
toulmin_value *toulmin_fact(toulmin_value *where, toulmin_value *expected, toulmin_value *actual);

/* --- do 함수: func(Context, Specs) error --- */
typedef toulmin_error *(*toulmin_do_func)(toulmin_context *ctx, toulmin_spec *const *specs,
                                          size_t n_specs, void *user_data);

/* --- Registry / FuncEntry / Usage --- */
#define TOULMIN_WILDCARD_NAME "*"

typedef enum toulmin_func_kind {
    TOULMIN_KIND_INVALID = 0,
    TOULMIN_KIND_RULE,
    TOULMIN_KIND_DO
} toulmin_func_kind;

/* FuncEntry. rule(verdict 규칙)과 do 중 정확히 하나만 둔다. name은 등록 이름(Go 키). */
typedef struct toulmin_func_entry {
    const char          *name;
    toulmin_verdict_func rule;
    toulmin_do_func      do_fn;
    const char          *usage;   /* YAML in:/out: (NULL = 빈 문자열) */
} toulmin_func_entry;

typedef struct toulmin_registry {
    const toulmin_func_entry *entries;
    size_t                    n;
} toulmin_registry;

toulmin_func_kind toulmin_kind_of(const toulmin_func_entry *e);
/* r[name]. 없으면 NULL. */
const toulmin_func_entry *toulmin_registry_find(const toulmin_registry *r, const char *name);
/* Registry.Validate: 항목별 오류를 이름 순으로 줄바꿈으로 이어 붙인다(errors.Join). 문제없으면 NULL. */
toulmin_error *toulmin_registry_validate(const toulmin_registry *r);
/* Registry.Check(dir): Validate + dir의 .c 파일(test_로 시작하는 파일 제외)에서 static이 아닌
   rule/do 서명 함수를 찾아 Funcs와 맞춘다. C 함수 이름은 "<접두사>_<snake(등록 이름)>"이어야 한다. */
toulmin_error *toulmin_registry_check(const toulmin_registry *r, const char *dir);

typedef struct toulmin_param { char *name; char *type; } toulmin_param;
typedef struct toulmin_usage {
    toulmin_param *in;  size_t n_in;  bool has_in;
    toulmin_param *out; size_t n_out; bool has_out;
} toulmin_usage;
/* ParseUsage. 성공 시 NULL + *out(호출자가 toulmin_usage_free). 실패 시 오류 + *out은 비어 있다. */
toulmin_error *toulmin_parse_usage(const char *s, toulmin_usage *out);
void           toulmin_usage_free(toulmin_usage *u);

#ifdef __cplusplus
}
#endif
#endif /* TOULMIN_H */
