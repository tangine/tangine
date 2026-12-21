# toulmin

<p align="center">
  <img src="images/toulmin.webp" alt="toulmin" width="100%">
</p>

[![version](https://img.shields.io/badge/version-v1.0.1-blue)](https://github.com/toulminhq/toulmin/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow)](https://opensource.org/licenses/MIT)

**if-else를 그만 중첩하라. 규칙을 선언하고, 관계를 선언하라.**

TypeScript, Python, Go, C, Rust 룰 엔진. 규칙은 함수다. 예외는 그래프 엣지다. DSL 없음. 사이드카 없음. 새 언어 없음.

이 저장소는 toulmin의 모든 포트를 언어별 폴더(`go/`, `ts/`, `py/`, `c/`, `rust/`)로 한곳에 담고, 포트들이 공유하는 개념과 논문을 함께 둔다. 설치·사용법·API 세부는 각 폴더의 README에 있다.

## 포트

| 언어 | 폴더 | 패키지 | 설치 |
|---|---|---|---|
| Go | [go/](https://github.com/toulminhq/toulmin/tree/main/go) | `github.com/toulminhq/toulmin/go/pkg/toulmin` | `go get github.com/toulminhq/toulmin/go/pkg/toulmin` |
| TypeScript | [ts/](https://github.com/toulminhq/toulmin/tree/main/ts) | npm `toulmin` | `npm install toulmin` |
| Python | [py/](https://github.com/toulminhq/toulmin/tree/main/py) | PyPI `toulmin` (planned) | `pip install toulmin` |
| C | [c/](https://github.com/toulminhq/toulmin/tree/main/c) | `toulmin` (C11 정적 라이브러리) | `c/` 폴더를 vendoring하고 `make build`, 또는 `make install` (그 README 참조) |
| Rust | [rust/](https://github.com/toulminhq/toulmin/tree/main/rust) | crate `toulmin` | `cargo add toulmin --git https://github.com/toulminhq/toulmin` |

Go 포트가 참조 구현이다. AI 에이전트용 매뉴얼은 [`go/MANUAL.md`](https://github.com/toulminhq/toulmin/blob/main/go/MANUAL.md)다.

## 예시

### TypeScript

```typescript
const isAuthenticated = (ctx, specs) => [ctx.get("user") != null, null]
const isIPBlocked     = (ctx, specs) => [blockedIPs.has(ctx.get("ip")), null]
const isInternalIP    = (ctx, specs) => [ctx.get("ip")?.startsWith("10."), null]
const isRateLimited   = (ctx, specs) => [/* ... */]
const isPremiumUser   = (ctx, specs) => [/* ... */]
const isIncidentMode  = (ctx, specs) => [/* ... */]

const g = new Graph("api:access")
const auth    = g.rule(isAuthenticated)
const blocked = g.counter(isIPBlocked)
const exempt  = g.except(isInternalIP)
blocked.attacks(auth)
exempt.attacks(blocked)

const limited  = g.counter(isRateLimited)    // Tuesday: rate limiting
limited.attacks(auth)
const premium  = g.except(isPremiumUser)     // Wednesday: premium bypass
premium.attacks(limited)
const incident = g.counter(isIncidentMode)   // Thursday: incident override
incident.attacks(premium)

const [verdict, evidence] = g.evaluate(newContext())
// verdict > 0: allow
```

### Python

```python
g = Graph("api:access")
auth    = g.rule(is_authenticated)
blocked = g.counter(is_ip_blocked)
exempt  = g.except_(is_internal_ip)
blocked.attacks(auth)
exempt.attacks(blocked)

verdict, evidence = g.evaluate(MapContext())
```

### Go

```go
g := toulmin.NewGraph("api:access")
auth    := g.Rule(isAuthenticated)
blocked := g.Counter(isIPBlocked)
exempt  := g.Except(isInternalIP)
blocked.Attacks(auth)
exempt.Attacks(blocked)

verdict, evidence, err := g.Evaluate(ctx)
```

### C

```c
toulmin_graph *g = toulmin_graph_create("api:access");
toulmin_rule *auth    = toulmin_graph_rule(g, is_authenticated, NULL);
toulmin_rule *blocked = toulmin_graph_counter(g, is_ip_blocked, NULL);
toulmin_rule *exempt  = toulmin_graph_except(g, is_internal_ip, NULL);
toulmin_rule_attacks(blocked, auth);
toulmin_rule_attacks(exempt, blocked);

toulmin_eval_result *res = NULL;
if (toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_OK) {
    bool allowed = res->verdict > 0;
    toulmin_eval_result_destroy(res);
}
```

요구사항이 늘어나면 각 규칙과 간선을 추가한다. 같은 요구사항을 if-else로 구현한 예를 살펴보자.

```go
// Monday
func isAuthenticated(ctx Context, backing Backing) (float64, any) {
    req, _ := ctx.Get("req")
    if req.(*Req).User != nil {
        return 1, nil
    }
    return -1, nil
}

// Thursday — 4 levels deep
if user != nil {
    if blockedIPs[ip] {
        if strings.HasPrefix(ip, "10.") { allow = true }
    } else if isRateLimited(ip) {
        if isPremium(user) {
            if !incidentMode { allow = true }  // losing track
        }
    } else { allow = true }
}
```

다음은 요일별 변경 과정이다.

```go
// Monday
if user != nil {
    if blockedIPs[ip] {
        if strings.HasPrefix(ip, "10.") {
            allow = true
        }
    } else {
        allow = true
    }
}

// Tuesday: "add rate limiting" — where does it go?
if user != nil {
    if blockedIPs[ip] {
        if strings.HasPrefix(ip, "10.") {
            allow = true
        }
    } else if isRateLimited(ip) {
        allow = false
    } else {
        allow = true
    }
}

// Wednesday: "premium users bypass rate limit"
if user != nil {
    if blockedIPs[ip] {
        if strings.HasPrefix(ip, "10.") {
            allow = true
        }
    } else if isRateLimited(ip) {
        if isPremium(user) {       // 3 levels deep
            allow = true
        }
    } else {
        allow = true
    }
}

// Thursday: "but not during incident response"
if user != nil {
    if blockedIPs[ip] {
        if strings.HasPrefix(ip, "10.") {
            allow = true
        }
    } else if isRateLimited(ip) {
        if isPremium(user) {
            if !incidentMode {     // 4 levels, losing track
                allow = true
            }
        }
    } else {
        allow = true
    }
}
```

toulmin: **요구사항마다 2줄, 기존 코드 변경 없음.** if-else: **매번 전체 구조 재작성.**

## 핵심 개념

아래 개념은 모든 포트가 공유한다. 예시는 Go 이름으로 쓴다. 언어별 API는 각 폴더의 README를 본다.

### 규칙은 함수다

```typescript
// TypeScript — number v in [-1, +1], or boolean (true → +1, false → -1)
const fn: RuleFunc = (ctx, specs) => [number | boolean, unknown]

// Python — float v in [-1, +1], or bool (True → +1, False → -1)
def fn(ctx: Context, specs: list[Spec]) -> tuple[float | bool, Any]: ...

// Go
func fn(ctx Context, backing Backing) (float64, any) // v in [-1, +1]; the (bool, any) form is deprecated, removed in the next cleanup

// C
bool toulmin_rule_func(...);     /* register with toulmin_graph_rule / _counter / _except */
toulmin_verdict_func(... double *out_verdict); /* register with toulmin_graph_rule_verdict / _counter_verdict / _except_verdict */
```

- `ctx` = get/set 기반의 요청별 컨텍스트 (사용자, IP, 컨텍스트)
- `specs` = 그래프 선언 시 `.with()` / `.with_spec()` / `.With()`로 설정되는 판정 기준
- 반환 = `(판정 결과, 증거)`. 증거는 도메인별 자유 타입.

```typescript
const isInRole: RuleFunc = (ctx, specs) => {
    const user = ctx.get("user")
    if (!user) return [false, null]
    const role = (specs[0] as RoleSpec).role
    return [user.role === role, user.role]
}
```

### Defeats Graph

세 종류의 노드, 두 종류의 엣지:

| 노드 | 역할 |
|---|---|
| **Rule** | 주장 — 공격받을 수 있다 |
| **Counter** | 반박 — 주장을 공격한다 (자기 결론 있음) |
| **Except** | 예외 — 공격만 한다 (자기 결론 없음) |

```go
g := toulmin.NewGraph("voting")
auth     := g.Rule(isAdult)
criminal := g.Counter(hasCriminalRecord)
expunged := g.Except(isExpunged)
criminal.Attacks(auth)      // criminal record attacks adult
expunged.Attacks(criminal)  // expungement neutralizes criminal record
```

**Except가 차별점이다.** "예외의 예외"를 if-else로는 구조적으로 표현할 수 없다. defeats graph에서는 엣지 한 줄이다.

**Supersedes는 크리스프한 우선권이다.** `Attacks`는 h-Categoriser에 가중치로 반영되지만 `winner.Supersedes(loser)`는 그렇지 않다. `winner`의 적용도 `a_eff > 0`이면 `loser`는 verdict가 낮아지는 게 아니라 집계에서 통째로 배제된다 — trace에 `Excluded`로 표시되고 순회 자체에 들어가지 않는다. 한 규칙이 다른 규칙과 저울질하는 게 아니라 그냥 우선해야 할 때 쓴다.

`a_eff`는 `winner` 자신의 `(v+1)/2`에 `Except` 게이트를 곱한 값이다(아래 참조). `Counter` 반박은 반영하지 않고, `Strict`인 winner는 `(v+1)/2` 그대로다. `a_eff`가 0.3처럼 일부만 남아도 loser 전체를 배제한다. 예: VIP 할인이 일반 할인을 배제한다. "정지된 VIP" 예외가 VIP 할인을 완전히 막으면 일반 할인은 배제되지 않아 고객은 일반 할인을 받는다. 예외 force가 0.5이거나 VIP 할인에 반박이 붙으면 배제는 유지된다. 배제된 규칙도 자기 배제권은 유지한다(`X > Y > Z`에서 `Y`가 배제돼도 `Z`는 배제된다). 네 포트 모두 지원한다(TS·Python `supersedes`, C `toulmin_rule_supersedes`).

### 순환 반박과 정규화

기본 모드에서는 순환을 거부한다. 순환을 허용하려면 평가할 때 `Recursive`를 선택한다. 자기 반박과 상호 반박을 포함한 강연결요소 안에서 이전 회차의 판정값으로 동시에 갱신한다. 다섯 언어에서 각 노드는 순환 밖의 유일한 최종 주장에 도달해야 한다. 순환 자체가 종점이면 규칙을 실행하기 전에 오류를 반환한다.

두 모드 모두 Alpha와 N을 선택할 수 있다. 생략하거나 0을 주면 각각 1이다. 음수와 비유한 값은 오류다. 아래 식에서 h는 반박자가 받은 공격까지 반영한 강도다.

```
h_j = (verdict_j + 1) / 2
S   = (Σ F_ji · h_j^N) / Alpha
```

Alpha가 커지면 반박에 덜 민감해지고, N이 커지면 부분적인 반박의 영향이 줄어든다. 예외의 곱셈에는 둘 다 적용하지 않는다. 순환 내부의 최초 반박 강도는 0이다. 최대 판정 변화가 1e-12 이하일 때 끝내며 4,096회 안에 수렴하지 않으면 오류를 반환한다. 예외가 포함된 반박 순환, 우선권 순환, 실행 순환은 허용하지 않는다.

공통 검증 사례에서 A와 B의 규칙 반환값은 1과 0.4이고, 서로를 반박하는 강도는 A→B 0.7, B→A 0.3이다. 반환값 0인 예외 E가 강도 0.25로 A를 공격한다. Alpha 1.5와 N 2를 쓰면 A와 B의 적용도는 0.875와 0.7, A가 별도 최종 주장을 공격할 때 두 내부 판정은 각각 0.65684948704와 0.06039114986이다.

### Verdict

h-Categoriser가 연속값 `[-1, +1]`을 계산한다:

```
raw(a) = w(a) / (1 + Σ raw(attackers))
verdict = 2 × raw - 1
```

| Verdict | 의미 |
|---|---|
| +1.0 | 주장 성립 |
| 0.0 | 판정불가 |
| -1.0 | 완전 반박 |

+쪽이 긍정, -쪽이 부정. 이진 판정이 아니다. **도메인이 해석**한다:

- 접근 제어: `verdict > 0` → 허용, `verdict ≤ 0` → 거부
- 모더레이션: `verdict ≤ 0` → 차단, `0 < v ≤ 0.3` → 검토, `> 0.3` → 허용
- 피처 플래그: `verdict > 0` → 활성

규칙의 주장을 긍정형으로 설계하면 verdict가 직관에 부합한다 — "접근 허용"(+1 = 허용), "파일 구조 준수"(+1 = 준수).

<a id="graded-rules-exceptions-and-attack-force"></a>

### 등급 규칙, 예외, 공격 강도

규칙 함수는 예/아니오 대신 얼마나 해당하는지를 반환할 수 있다. 네 포트가 아래 의미론을 똑같이 따른다. 예시는 Go 이름으로 쓴다.

| | Go | TypeScript | Python | C |
|---|---|---|---|---|
| 등급 규칙 | `(float64, any)` | `[number, unknown]` | `(float, Any)` | `toulmin_verdict_func` + `toulmin_graph_*_verdict` |
| 공격 강도 | `Attacks(t, f)` | `attacks(t, f)` | `attacks(t, force=f)` | `toulmin_rule_attacks_with_force(r, t, f)` |
| 적용도 | `EvalResult.Applicability` | `applicability` | `applicability` | `toulmin_eval_result.applicability` |
| 규칙 자체의 v | `TraceEntry.RuleVerdict` | `ruleVerdict` | `rule_verdict` | `toulmin_trace_entry.rule_verdict` |
| 잘못된 force·qualifier | panic | 예외 | `ValueError` | `TOULMIN_ERR_INVALID_ARG` |
| 잘못된 규칙 verdict | `Evaluate` 오류 | 오류 | `RuntimeError` | `TOULMIN_ERR_RULE` |

TypeScript와 Python에서 수도 boolean도 아닌 반환값(`undefined`, `None`)은 "거짓"이 아니라 오류다.

```go
func fn(ctx Context, backing Backing) (float64, any) // v in [-1, +1]
```

| `v` | 의미 |
|---|---|
| `+1` | 완전히 해당 (옛 `true`) |
| `0` | **반쯤 해당** |
| `-1` | 해당 없음 (옛 `false`) |

**해당 없음은 0이 아니라 −1이다. 0은 '반쯤 해당'이다.** bool에 익숙한 대로 "아니오"를 `return 0, nil`로 쓰면 규칙이 꺼지지 않는다. 적용도 0.5로 Active인 채 남고, 공격자도 평가되고, 그래프에 계속 반영된다. 판정이 조용히 틀어지며, **엔진은 이를 검출하지 못한다 — 0은 합법적인 값이므로 사용자가 알아서 조심해야 한다.** 해당하지 않으면 `-1`을 반환한다.

- `v`는 `[-1, +1]` 안이어야 한다. NaN이나 범위를 벗어난 값은 오류다. `Evaluate`/`Run`이 멈추고 `rule "<id>": rule verdict <v> out of range [-1, 1]`를 반환한다(규칙 panic과 같은 경로).
- 옛 Go `(bool, any)` 규칙 시그니처는 deprecated이며 다음 정리 때 제거한다. `(float64, any)`로 쓰고 `1`·`-1`을 돌려준다.
- `v > -1`이면 Active다. `v == -1`일 때만 공격자 평가를 건너뛴다(지연 평가).
- `TraceEntry.RuleVerdict`에 규칙 자체의 `v`가 남는다. `TraceEntry.Activated`는 `v > -1`로 유지된다.

반박(Counter)과 예외(Except)는 이제 다르게 계산한다:

```
a      = (v + 1) / 2                               own applicability
S      = Σ_counter  F · (v_j + 1) / 2              rebuttals: denominator
a_eff  = a · Π_except (1 − F · (v_j + 1) / 2)      exceptions: multiplicative gate
raw    = q · a_eff / (1 + S)
verdict = 2 · raw − 1
```

- **Counter**(반박)는 결론에 맞서는 주장이다. 지금처럼 분모에 들어간다.
- **Except**(예외)는 "이 경우엔 규칙이 적용되지 않는다"는 말이다. 분모에 더하지 않고 대상의 적용도를 깎는다. 완전히 해당하는 예외 하나면 대상은 `-1`이 된다. `v = 0.5`인 예외 셋이면 적용도가 `(1 − 0.75)³ ≈ 0.016`만 남는다. (이전에는 예외 셋이 붙어도 `-0.5`까지만 내려갔다.)
- `Strict` 규칙은 둘 다 무시한다. `Supersedes`(크리스프 배제)는 배제자의 `a_eff > 0`일 때만 배제하므로, 예외가 배제자를 완전히 막으면 배제도 풀린다.
- `EvalResult.Applicability`가 각 warrant의 `a_eff`를 알려 준다.

`Attacks`는 선택 인자로 공격 강도 `F ∈ [0, 1]`을 받는다. 기본값은 `1`이다:

```go
blocked.Attacks(auth)       // F = 1 (unchanged behaviour)
hint.Attacks(auth, 0.3)     // a weak rebuttal
partial.Attacks(rule, 0.5)  // an exception that removes at most half of the applicability
```

`F`는 반박 항과 예외 게이트 양쪽에 곱해진다. 값을 둘 이상 주거나 NaN이거나 `[0, 1]`을 벗어나면 선언 시점에 panic한다(`Qualifier`와 같은 관례).

### Level

연속값 verdict와 직교하는 축으로, 각 규칙은 크리스프한 리포팅 `Level`을 가진다 — `Unset` / `Fail` / `Review` — 하류 집계용이다(예: `Fail`이 하나라도 있으면 FAIL, 없고 `Review`가 있으면 REVIEW, 아니면 PASS). 기본값으로 `Counter`는 `Fail`, `Except`는 `Review`를 보고하며, `rule.Level(l)`로 이를 재정의한다(`Unset`으로 되돌리는 것도 가능). `TraceEntry.Level`로 노출된다.

```go
overdrawn := g.Counter(isOverdrawn).Level(toulmin.Fail)
```

## Run

`Evaluate`는 결론 하나의 판정값과 근거를 돌려주고 성공한 판정을 맥락에 기록한다. `Run`은 먼저 판정한 뒤 **행동한다**:
전체 패스를 수행하고, **Active** 노드마다 핸들러를 하나 발화한다. 노드는 규칙이 적용되고
**우세**할 때(`activated && verdict > 0`) Active이며, 이벤트는 이 하나뿐이다. 다른 노드의
결과가 궁금하면 반환된 trace를 읽는다: `verdict > 0` 우세, `verdict <= 0` 패배,
`activated == false` 미적용.

**실행 합성(execution composition).** 규칙은 자기 노드가 **Active**일 때 같은 ctx로 하위
그래프를 Run하도록 선언할 수 있다 — 그래프의 그래프. 판정은 `Attacks`를 따라 *위로* 합성되고
(verdict가 위로 흐른다), 실행은 `Run`을 따라 *아래로* 합성된다(하위 그래프의 verdict는 격리되고
에러만 전파된다). 실행 합성은 DAG여야 한다 — 사이클은 사전에 거부되고, 깊이는 64로 제한된다.

`RunOn` 핸들러 + `Run(g)` 실행 합성은 Go, TypeScript, Python, C 포트 모두에서 제공된다. 핸들러 시그니처, trace API, 평가 옵션, spec, 테스트 헬퍼, 프레임워크 패키지는 각 언어 폴더에 있다([포트](#포트) 참조).

## TANGEUL

이 엔진 위에 컴파일되는 마크다운 정책 언어 TANGEUL(파서·검증기·코드 생성·effect 분석·saga 런타임·`tango` CLI)은 별도 저장소에 있다: [github.com/toulminhq/tango](https://github.com/toulminhq/tango).

## 왜 toulmin인가

### vs if-else

- 규칙 추가: `new.Attacks(existing)` 한 줄 vs 중첩 구조 전체 리팩터링
- 예외 처리: 엣지 선언 vs 조건문 안에 조건문
- 판정 근거: `Evaluate(EvalOption{Trace: true})` 내장 vs 별도 로깅 구축
- 테스트: 규칙 함수 단위 테스트 vs 조합 폭발

### vs OPA/Casbin/Cedar

| | toulmin | OPA | Casbin | Cedar |
|---|---|---|---|---|
| 규칙 언어 | **TS/Python/Go/C 함수** | Rego (DSL) | PERM 모델 (설정) | Cedar (DSL) |
| 예외 처리 | **defeats graph** | 규칙 우선순위 | 정책 우선순위 | forbid/permit |
| 예외의 예외 | **Except** | 없음 | 없음 | 없음 |
| 판정 | **연속값 [-1,1]** | allow/deny | allow/deny | allow/deny |
| 판정 근거 | **Trace 내장** | Decision log | 없음 | 없음 |
| 의존성 | **없음** | Go + Rego 런타임 | Go | Rust + FFI |
| 학습 곡선 | 쓰는 언어만 알면 됨 | Rego 학습 필요 | PERM 모델 학습 | Cedar 문법 학습 |

### 학술적 기반

| 구성 요소 | 출처 |
|---|---|
| 6요소 논증 구조 | Toulmin (1958) |
| strict/defeasible/defeater | Nute (1994) |
| h-Categoriser | Amgoud & Ben-Naim (2013, 2017) |

## 논문

- [Claim, Not Fact: 툴민 논증 모델의 소프트웨어 규칙 엔진 적용](paper-toulmin-applying.ko.md) ([English](paper-toulmin-applying.md)) — CC BY 4.0 (`NOTICE` 참조)

## 사용 사례

- **[filefunc](https://github.com/park-jun-woo/filefunc)** — LLM 네이티브 Go 코드 구조 도구. `validate` 명령이 toulmin defeats graph로 규칙 예외(F5, F6 등)를 처리한다.

## 이름

이 프로젝트는 철학자 스티븐 툴민(Stephen Toulmin, 1922–2009)의 논증 모델을 구현하며, 이름도 그 모델에서 따왔다. 툴민 본인, 유족, 관련 기관과 관계가 없고 그들의 승인이나 후원을 받지 않은 독립 프로젝트다.

## 기여자

[박준우](https://github.com/park-jun-woo)가 설계와 개발을 주도하고, [OpenAI Codex](https://github.com/codex)와 Claude가 구현과 문서 작성에 참여했다.

## 라이선스

MIT. 논문은 CC BY 4.0이다 — `NOTICE` 참조.

## Go에서 여러 논증을 한 틱 평가하기

한 그래프는 한 논증이다. 한 틱에는 일반 그래프와 종료 그래프가 각각 하나 이상 있어야 한다. 두 집합에 속하는 모든 그래프의 이름은 비어 있지 않고 서로 달라야 한다.

```go
stops, err := toulmin.Tick(ctx, []*toulmin.Graph{a, b}, []*toulmin.Graph{done}, nil)
if err != nil {
    return err
}
finished := stops["done"].Verdict > 0 // 종료 그래프 이름이 done인 예
```

일반 그래프들은 직전 판정만 읽는다. 처음 참여해 판정이 없는 그래프의 초기값은 0이고 근거는 없다. 종료 그래프들은 이번 일반 판정과 직전 종료 판정을 읽는다. 두 단계가 성공하면 모든 판정을 함께 `ctx["judgments"]`에 저장하고 종료 판정들을 이름별로 반환한다. 네 번째 인자로 그래프 이름별 `map[string]toulmin.EvalOption`을 줄 수 있다.

호출자가 같은 맥락으로 다음 틱을 시작하고 종료 조건과 횟수 상한을 관리한다. 다른 입력을 평가할 때는 새 맥락을 사용한다. 한 맥락에는 한 번에 하나의 틱만 실행한다. 규칙은 입력과 근거를 변경하지 않아야 한다. 각 그래프가 맥락에 쓴 임시 값은 공유하지 않는다. 외부 부작용은 되돌릴 수 없다.
