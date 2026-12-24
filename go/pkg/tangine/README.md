# pkg/tangine

툴민 논증 모델 기반 규칙 엔진의 핵심입니다. 반박 그래프와 부호 있는 분할 정규화(코드 주석의 shunting, 분로 평형)를 이용해 판정합니다.

## 그래프 연결

`Evaluate`, `EvaluateTrace`와 `Run`은 규칙 실행 전에 연결을 검사합니다. backing과 수량 조건을 적용한 최종 규칙 식별자는 고유해야 합니다. 같은 출발·도착 쌍의 간선은 `Attacks`와 `Supports`를 합쳐 한 번, `Supersedes`로 한 번만 만들 수 있고 양 끝이 같은 그래프에 속해야 합니다. nil이나 지원하지 않는 규칙 함수, 잘못된 반박 강도, nil 하위 그래프도 평가 오류입니다.

## 규칙 함수 시그니처

```go
func(ctx Context, backing Backing) (float64, any)
// ctx = Context interface with Get/Set for per-request facts
// backing = fixed criteria attached via .With() at declaration
// returns (v, evidence), v in [-1, +1]: +1 fully applies, 0 undecided, -1 does not apply
```

기존 `(bool, any)` 형식은 폐기 예정이며 다음 정리 때 제거합니다.

**적용되지 않으면 −1입니다. 0은 절반만 적용한다는 뜻입니다.** 부정할 때 `return 0, nil`을 쓰면 적용도 0.5로 활성화되어 반박까지 계산하고 그래프에 영향을 줍니다. **0도 유효한 값이므로 엔진이 이 실수를 감지할 수 없습니다.**

- NaN이나 `[-1, +1]` 범위를 벗어난 값은 실행 오류입니다. `safeCall`에서 패닉과 같은 경로로 처리하며 `Evaluate`와 `Run`은 `rule "<id>": rule verdict <v> out of range [-1, 1]`을 반환합니다.
- 판정이 −1인 규칙도 지지를 받을 수 있습니다. 지지가 없으면 입력을 건너뜁니다.


## 공개 API

### 그래프 구성

| 함수 | 파일 | 설명 |
|---|---|---|
| `NewGraph(name)` | new_graph.go | 그래프 빌더 생성 |
| `g.Rule(fn)` | graph_rule.go | 일반 규칙을 등록하고 `*Rule` 반환. `.With(spec)`, `.Qualifier(q)` 연결 가능 |
| `g.Counter(fn)` | graph_counter.go | 반박 규칙을 등록하고 `*Rule` 반환. `.With(spec)`, `.Qualifier(q)` 연결 가능 |
| `g.Except(fn)` | graph_except.go | 예외 규칙을 등록하고 `*Rule` 반환. `.With(spec)`, `.Qualifier(q)` 연결 가능 |
| `rule.Supports(target, force ...float64)` | rule_supports.go | Attacks와 같은 강도 범위로 지지 선언 |
| `rule.Attacks(target, force ...float64)` | rule_attacks.go | `*Rule`에서 반박 간선 선언. `F` 범위는 `[0, 1]`, 기본값은 `1`. 여러 값이나 NaN, 범위 밖의 강도는 평가 오류 |
| `rule.Supersedes(target)` | rule_supersedes.go | 적용도 `a_eff > 0`일 때 대상을 집계에서 배제하고 `TraceEntry.Excluded` 설정. Except는 반영하고 Counter는 제외하며 분로 계산에는 참여하지 않음 |
| `rule.With(spec)` | rule_with.go | Spec을 누적해서 연결 |
| `rule.Level(l)` | rule_level.go | 보고용 `Level`(`Unset`/`Fail`/`Review`) 설정. `Unset`도 역할 기본값보다 우선하며 연속 호출 가능 |
| `g.Evaluate(ctx, opt ...EvalOption)` | graph_evaluate.go | 판정 하나와 근거, 오류 반환 |
| `g.EvaluateTrace(ctx, opt ...EvalOption)` | graph_evaluate_trace.go | 오류 앞에 추적 결과도 반환 |
| `g.Run(ctx, opt ...EvalOption)` | graph_run.go | 전체를 먼저 평가한 뒤 활성 노드별로 그래프 전체의 `Trace`를 전달해 `RunOn` 처리기와 하위 그래프 실행. `([]EvalResult, Trace, error)` 반환 |
| `rule.RunOn(h)` | rule_run_on.go | 노드가 활성(`Activated`)이고 최종 판정이 양수일 때 실행할 처리기 등록 |
| `rule.Run(g)` | rule_run.go | 활성 시 하위 그래프 `g`를 실행하는 간선 선언. nil이면 평가 실패 |
| `Tick(ctx, graphs, stops, options)` | tick.go | 일반 그래프와 종료 그래프를 한 틱 평가하고 종료 판정을 이름별로 반환 |
| `TickWithAction(ctx, graphs, stops, options, action)` | tick.go | 두 단계 사이에 `action`을 한 번 실행하는 `Tick` |
| `NewContext()` | new_context.go | Context 인터페이스를 구현하는 `*MapContext` 생성 |

`Run`은 Trace와 Duration 옵션을 끄고 전체를 평가합니다. 적용되어 승리한 **활성** 노드(`Activated && Verdict > 0`)의 `RunOn`만 규칙 등록 순서대로 실행합니다. 패배·비활성 처리기는 없습니다. 처리기 오류나 패닉이 발생하면 즉시 중단하고 실행 전에 구성한 추적과 함께 반환합니다. `Evaluate`는 처리기를 호출하지 않아 멱등성을 유지합니다.

처리기 시그니처는 `func(self TraceEntry, t Trace) error`입니다. `self`는 처리기 자신의 노드이며 `t`는 `Run`이 반환하는 동일한 읽기 전용 `Trace`입니다. 메서드는 다음 세 개입니다.

| 메서드 | 파일 | 반환값 |
|---|---|---|
| `t.All()` | trace_all.go | `[]TraceEntry` — 등록 순서대로 모든 노드 |
| `t.Get(name)` | trace_get.go | `(TraceEntry, bool)` — 짧은 이름으로 조회한 노드 하나 |
| `t.Ctx()` | trace_ctx.go | `Context` — 현재 Run의 맥락 |

엔진이 `self`를 첫 인자로 주므로 동적 접미사가 붙은 이름으로 자신을 찾을 필요가 없습니다. `t.All()`은 그래프의 최종 상태이며 감사 로그, 설명, `t.All()[i].Verdict` 기반 임계값 판정에 유용합니다. `t.Ctx()`는 `TraceEntry.Ground`에 `any`로 담긴 값을 `Context`로 제공합니다.
다른 노드는 `t.All()`에서 살펴봅니다. `Verdict > 0`은 승리, `Verdict <= 0`은 패배, `Activated == false`는 미적용입니다. `TraceEntry`에 반박 간선 정보가 없어 `RunView.Attackers(name)` 대신 `t.All()[i].Verdict`를 확인합니다. `ctx`는 변경 가능하며 추적은 판정 기록입니다. `TraceEntry.Ground = ctx`이므로 `json.Marshal`을 쓰려면 직렬화 가능한 값만 보관하세요.

#### 실행 조합

`rule.Run(g)`는 노드가 **활성**일 때 같은 `ctx`로 하위 그래프 `g`를 실행하는 간선입니다. `Attacks`는 대상에 판정을 전달하고 `Run`은 자식 그래프를 실행합니다. 두 처리 방식이 공존할 수 있으며 `RunOn` 처리기 다음에 하위 그래프가 실행됩니다.
하위 그래프는 판정과 추적을 독립적으로 유지하고 오류만 `run "node" → "subgraph": ...`로 감싸 전파합니다. 실행 관계는 DAG여야 합니다. `Run` 진입 시 `detectRunCycle`로 정적 순환을 검사하고 실행 중에도 `runMaxDepth = 64`로 재귀를 제한합니다. 두 경로에서 같은 그래프를 공유할 수 있습니다. `Run(nil)`은 평가에 실패합니다.

### 시험 도구

| 함수 | 파일 | 설명 |
|---|---|---|
| `RunCases(t, g, cases)` | run_cases.go | 그래프에 표 기반 테스트 실행 |
| `VerdictAbove(v)` | verdict_above.go | 기댓값 verdict > v |
| `VerdictAtMost(v)` | verdict_at_most.go | 기댓값 verdict <= v |
| `VerdictBetween(lo, hi)` | verdict_between.go | 기댓값 lo < verdict <= hi |
| `NoResult` | no_result.go | 활성 보증 규칙이 없다고 기대 |

### 도구

| 함수 | 파일 | 설명 |
|---|---|---|
| `DetectCycle(edges)` | detect_cycle.go | DFS 순환 검출 |
| `FuncName(fn)` | func_name.go | 짧은 함수명 추출 |

## 타입

| 타입 | 파일 | 설명 |
|---|---|---|
| `Spec` | spec.go | `SpecName() string`, `Validate() error` 인터페이스 |
| `Backing` | backing.go | `Find`로 검색하는 Spec 모음(`[]Spec`) |
| `EvalOption` | eval_option.go | 평가 옵션(Method, Alpha, N, Trace, Duration) |
| `EvalMethod` | eval_method.go | 판정 계산 방식. `Matrix`(기본)는 비순환만, `Recursive`는 순환도 허용 |
| `Graph` | graph.go | 그래프 빌더 |
| `Rule` | rule.go | 규칙 참조 |
| `RuleMeta` | rule_meta.go | 규칙 메타데이터(Name, Qualifier, Strength, Defeats, Backing, Grounds, Fn, Level, LevelSet, RunOn, RunGraph) |
| `NodeHandler` | node_handler.go | 처리기 시그니처 `func(self TraceEntry, t Trace) error` |
| `Trace` | trace.go | 한 번의 Run에 대한 읽기 전용 노드와 맥락(`All()`, `Get(name)`, `Ctx()`) |
| `EvalResult` | eval_result.go | 판정, 근거, `Applicability`(`a_eff`), 추적 |
| `TraceEntry` | trace_entry.go | 규칙별 평가 기록. Name은 주장, Ground는 ctx, Backing은 근거 자료, Verdict는 판정. `RuleVerdict`는 자체 `v`, `Activated`는 `v > -1` 또는 지지를 받은 상태(`S > 0`, Strict 제외), `Excluded`는 집계 제외 여부, `Level`은 보고 등급 |
| `Strength` | strength.go | Defeasible / Strict / Defeater |
| `Level` | level.go | 보고 등급 `Unset` / `Fail` / `Review` |
| `Fact` | fact.go | 선택적인 구조화 근거 관례 `{Where, Expected, Actual any}` |
| `TestCase` | test_case.go | 표 기반 시험 사례(Name, Context, Option, Expect) |
| `Context` | context.go | `Get(key string) (any, bool)`, `Set(key string, value any)` 인터페이스 |
| `CtxRef` | ctx_ref.go | `InSpec`의 최상위 또는 `map[string]any`·`[]any` 안의 맥락 참조. `Backing.Get`과 `Arg`가 읽을 때 현재 맥락으로 해석하며 저장값은 유지 |
| `MapContext` | map_context.go | 결과 메모를 포함한 기본 Context 구현 |
| `Expectation` | expectation.go | 판정 검증 함수 `func([]EvalResult) error` |

## 규칙 결과 메모

`NewContext`로 만드는 `*MapContext`나 이를 내장한 호스트는 맥락이 바뀌기 전까지 동일한 규칙 함수와 동일한 입력값의 조합을 한 번만 계산합니다. 입력은 ctx 경로와 `CtxRef`를 해석한 backing 값입니다. 다른 그래프, 재평가, 추적도 결과를 공유하며 동시 요청은 진행 중인 호출을 기다립니다. `Set`마다 기록을 비웁니다. 메모 수명은 맥락과 같고 전역 캐시는 없습니다. 이름 있는 함수와 메서드 표현식만 저장합니다. 클로저, 메서드 값, 제네릭 인스턴스는 서로 다른 상태가 코드를 공유하므로 매번 실행합니다. 판정·근거·측정 시간을 그대로 반환하므로 추적도 동일합니다. `*MapContext`를 내장하지 않으면 메모를 쓰지 않으며, 내장했다면 `MapContext.Set`을 통해 기록해야 합니다.

## 분로 평형

```text
signal(j) = max(0, V_j)
S = Σ Supports F · signal(j)^N
A = Σ Attacks F · signal(j)^N   (except gates excluded)
G = Π Except (1 − F · signal(j))
R = Alpha + S + A
V* = (Alpha · V0 + S − A) / R
V = q · G · (1 + V*) − 1
V_next = V + (V_prev − V) · exp(−R)
```

비순환 노드는 V를 사용합니다. `Recursive`의 순환 노드는 V0에서 시작해 직전 회차 값으로 V_next를 동시에 갱신합니다. 평형값과의 최대 오차가 1e-12 이하이면 끝나고, 4,096회 안에 수렴하지 않으면 오류입니다. Strict는 입력 신호를 무시하고 q만 적용합니다. 적용도는 반박과 무관하게 `G · (Alpha · (1 + V0)/2 + S)/(Alpha + S)`이며 양수일 때만 Supersedes가 대상을 배제합니다.

## Level — 보고 등급

`Level`(`level.go`)은 `[-1, 1]` 판정과 독립적인 규칙별 등급입니다. reins 같은 소비자는 `Fail`이 하나라도 있으면 FAIL, 없으면 `Review` 여부로 REVIEW 또는 PASS를 정합니다. `Unset`은 보고할 등급이 없는 제로값입니다.

`Run`과 추적을 켠 `Evaluate`는 다음 순서로 `TraceEntry.Level`을 정합니다.

- `rule.Level(l)`을 호출했다면 해당 값이 우선합니다. `Level(Unset)`도 기본값을 해제합니다.
- 나머지는 역할 기본값(`default_level_for_role.go`)을 적용합니다. `counter`는 `Fail`, `except`는 `Review`, `rule` 등은 `Unset`입니다.

`Unset`(0)도 의미가 있으므로 `TraceEntry.Level`을 직렬화할 때 `omitempty`를 사용하지 않습니다.

## Fact — 구조화한 근거

`Fact{Where, Expected, Actual any}`(`fact.go`)는 규칙의 두 번째 반환값인 `any` 근거를 표현하는 선택적 관례입니다. 엔진은 이를 해석하지 않고 `TraceEntry.Evidence`와 `EvalResult.Evidence`에 전달합니다. 소비자는 `evidence.(Fact)`로 위반 위치와 수치를 얻습니다. 그래프의 `Trace.All()`·`Trace.Get(name)` 또는 보증별 `EvalResult.Name`과 `.Evidence`로 규칙별 근거를 찾습니다. (판정, 원인 규칙 ID, Fact)의 결정성은 규칙 함수가 순수하고 결정적일 때 성립하며 엔진이 이를 강제하지는 않습니다.

## 내부 파일

| 파일 | 설명 |
|---|---|
| validate_spec.go | Spec 인터페이스 구현 검사 |
| validate_spec_fields.go | Spec 구조체의 함수 필드 거부 |
| eval_context.go | 지연 평가 공유 상태 |
| eval_context_calc.go | 분로 방식의 재귀 판정 |
| eval_context_combine.go | `equilibrium`을 호출해 노드 판정만 반환 |
| eval_context_equilibrium.go | 지지·반박 합과 예외 게이트로 평형값과 이완 속도 계산 |
| eval_context_settle.go | `V = q·G·(1+V*) − 1`을 `[-1, 1]`로 자르고 적용도와 판정을 기록 |
| eval_context_solve_cycle.go | 순환 성분의 동기 고정점 반복 |
| eval_context_index_cycles.go | 순환 성분을 찾고 예외가 낀 순환과 종점 순환을 거부 |
| eval_context_set_outcome.go | 규칙의 `v`, 활성 여부와 근거 저장 |
| eval_context_edge_force.go | 반박·지지 간선 강도(기본 1) |
| eval_context_is_except_attacker.go | 반박자가 예외로 작용하는지 확인 |
| eval_context_calc_trace.go | 추적과 선택적 시간 측정을 포함한 분로 계산 |
| eval_context_eval_rule.go | 규칙 함수 하나 평가 |
| eval_context_record_trace.go | 선택적 시간 측정과 추적 기록 |
| eval_context_reset.go | 보증 사이 상태 초기화 |
| eval_method.go | EvalMethod 타입(Matrix, Recursive) |
| resolve_option.go | 가변 인자에서 EvalOption 해석 |
| new_eval_context.go | 그래프로 평가 맥락 구성 |
| build_attacker_set.go | 모든 반박자 노드의 집합 구성 |
| build_edges_from_rules.go | RuleMeta에서 간선 맵 구성 |
| collect_trace.go | 평가 추적 항목 수집 |
| defeat_edge.go | 내부 반박 간선 구조체 |
| func_id.go | 전체 경로 함수 식별자 |
| rule_id.go | 규칙 식별자(funcID + spec) |
| short_name.go | 전체 경로에서 짧은 이름 추출 |
| infer_role.go | 그래프 위치로 규칙 역할 추론 |
| default_level_for_role.go | 역할별 기본 등급(counter→Fail, except→Review, 나머지 Unset) |
| eval_context_effective_level.go | 명시적인 설정을 우선해 적용 등급 결정 |
| is_warrant.go | 보증 노드 확인 |
| to_rule_func.go | any를 규칙 함수로 변환(float64 유지, 구형 bool 감싸기) |
| bool_rule_func.go | 구형 bool 규칙 함수 변환(true → +1, false → −1) |
| attack_force.go | `Attacks`의 선택 강도 해석과 검증 |
| safe_call.go | 패닉을 처리하고 판정 범위를 검사하며 규칙 호출 |
| safe_call_handler.go | 패닉을 처리하며 노드 처리기 호출 |
| graph_evaluate_internal.go | Evaluate의 지연 평가와 Run의 전체 평가가 공유하는 로직 |
| eval_context_fill_all.go | 미실행 노드 계산으로 비활성 상태까지 채움 |
| graph_run_depth.go | Run 재귀 실행, 추적 구성, 활성 노드의 RunOn과 하위 그래프 실행, 깊이 제한(runMaxDepth) |
| tick_phase.go | 공통 스냅샷으로 한 단계의 그래프들을 평가 |
| detect_run_cycle.go | RunGraph 간선을 3색 DFS로 검사하고 실행 순환 거부 |
| backing_find.go | Backing에서 타입으로 Spec 검색 |

## 목록 판정

`g.Rule(check).All("files", "file")`은 슬라이스·배열·스트림 항목 판정의 최솟값을 취합니다. `g.Except(blocked).Any("files", "file").Attacks(valid)`는 최댓값을 예외로 적용합니다. 빈 슬라이스는 All에 +1, Any에 −1을 줍니다. `func(context.Context, func(any) error) error` 꼴의 스트림도 받습니다. 키가 없거나 셋 중 어느 것도 아니면 실패합니다. 항목은 각자 메모와 쓰기 공간을 갖고 부모 값을 읽습니다. `[]EvalResult` 근거를 순서대로 보존하며 결과가 정해진 뒤에도 잘못된 판정은 거부합니다. −1인 보증은 비활성입니다.

## 판정 기록

그래프 평가에 성공하면 맥락의 `judgments[그래프 이름]`에 최신 결과를 기록합니다. 읽기 전용 기록에는 `verdict`와 근거 및 요청한 추적을 담은 `results`가 있습니다. 실패하면 직전 성공 기록이 유지됩니다. `Run` 실행은 별개입니다. 근거는 호스트 소유로 불변으로 다뤄야 합니다.

`Tick`의 일반 그래프들은 직전 틱의 공통 스냅샷만 읽습니다. 종료 그래프들은 이번 일반 판정 전체와 직전 종료 판정을 읽습니다. 두 단계가 모두 성공해야 판정을 공개합니다. 기록이 없는 참가 그래프는 판정 0, 근거 없음에서 시작합니다.
