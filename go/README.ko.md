# toulmin — Go

[toulmin](https://github.com/toulminhq/toulmin)(Toulmin 논증 모델 기반 규칙 엔진)의 Go 포트이자 참조 구현이다. 규칙은 Go 함수다. 예외는 그래프 엣지다.

모든 포트가 공유하는 개념(defeats graph, verdict, 등급 규칙, 공격 강도, Level, Run)은 [toulmin 저장소 README](https://github.com/toulminhq/toulmin/blob/main/README.ko.md)에 있다. 이 README는 Go API를 다룬다.

- [`MANUAL.md`](MANUAL.md) — AI 에이전트용 매뉴얼(영어)
- [`pkg/README.md`](pkg/README.md), [`pkg/toulmin/README.md`](pkg/toulmin/README.md) — 패키지 참조

## 시스템 틱의 기억

`EvalOption.Retention`은 사안별 이전 판정의 비중이다. 기본값 0이면 순수 판정을 그대로 쓴다. `Tick`에서만 이전 판정과 새 판정을 가중 평균하며 이전 기록이 없으면 0이다. 종료 사안이 보는 값도 이 평균이다. 근거는 이번 틱에 얻은 근거다.

```go
support.Supports(claim, 0.5)
support.Strengthen(claim, 0.2, 0, 0.8)
counter.Attacks(claim, 0.5)
counter.Weaken(claim, 0.2, 0.1, 0.2)
```

두 메서드는 같은 출발·도착 규칙 사이에 마지막으로 연결한 간선에 한 번만 쓴다. 인수는 대상, 변화율, 회복률, 선택적 경계다. 강화 상한 기본값은 2이고 약화 하한 기본값은 0이다. 경계는 절대 세기다. 강화 상한은 초기 세기부터 2까지, 약화 하한은 0부터 초기 세기까지 허용한다. 초기 세기와 변화율, 회복률은 0~1이다.

현재 세기 w, 초기 세기 b, 출발 규칙의 양수 판정 x, 회복률 r일 때 다음 세기는 `w × (1 + k × x) + r × (b − w)`를 경계 안으로 제한한 값이다. k는 강화 시 양수, 약화 시 음수다. 그래프 내부의 수렴 반복은 세기를 바꾸지 않는다. 성공한 틱만 다음 상태를 같은 실행 맥락에 남긴다. 독립된 입력은 새 맥락으로 시작한다. `Trace: true`이면 `EvalResult.TickTrace`에 이전·원시·유지 판정과 간선별 초기·현재·다음 세기가 나온다.

## 설치

```bash
go get github.com/toulminhq/toulmin/go/pkg/toulmin
```

## 빠른 시작

```go
g := toulmin.NewGraph("api:access")
auth    := g.Rule(isAuthenticated)
blocked := g.Counter(isIPBlocked)
exempt  := g.Except(isInternalIP)
blocked.Attacks(auth)
exempt.Attacks(blocked)

verdict, evidence, err := g.Evaluate(ctx)
```

비순환 그래프 하나는 하나의 주장만 평가한다. `Attacks`와 `Supports`를 따라가면 모든 경로가 같은 일반규칙에서 끝나야 한다. 빈 그래프, 서로 독립된 주장, 종점이 여러 개인 그래프는 규칙을 실행하기 전에 오류를 반환한다. `Supersedes`는 보고용 관계이므로 독립된 주장을 연결하지 않는다.

`Evaluate`는 결론의 연속 판정값(`float64`), 결론 규칙이 반환한 근거(`any`), 실행 오류(`error`)를 돌려준다. `EvaluateTrace`는 오류 앞에 이번 호출의 `[]TraceEntry`를 추가한다. 여러 판단은 별도 그래프로 평가한다. 이 판정들로 새로운 결론을 내려면 후속 그래프가 `ctx["judgments"][사안명]["verdict"]`를 근거로 읽어 판단한다.

규칙 함수:

```go
func fn(ctx Context, backing Backing) (float64, any) // v ∈ [-1, +1]. (bool, any) 꼴은 deprecated, 다음 정리 때 제거
```

## 평가 옵션

```go
ctx := toulmin.NewContext()
ctx.Set("req", req)
verdict, evidence, err := g.Evaluate(ctx)                                                         // 기본 (비순환)
verdict, evidence, err = g.Evaluate(ctx, toulmin.EvalOption{Trace: true})                          // trace 포함
verdict, evidence, err = g.Evaluate(ctx, toulmin.EvalOption{Duration: true})                       // 소요시간 측정 (trace 자동 활성화)
```

### 지지와 반박의 계산

기본값 `Matrix`는 DAG만 허용한다. `Evaluate`와 `Run`에서 `Recursive`를 선택하면 자기 반박과 상호 반박을 허용한다. `Trace`는 평가 기록을 남기며 `Duration`은 기록과 실행 시간 측정을 함께 켠다.

```go
opt := toulmin.EvalOption{Method: toulmin.Recursive, Alpha: 2, N: 1}
verdict, evidence, err := g.Evaluate(ctx, opt)
```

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

`source.Supports(target, force)`는 지지, `source.Attacks(target, force)`는 반박을 전달한다. force는 0부터 1까지이며 생략하면 1이다. 예외의 Attacks는 G에만 반영한다. Strict는 모든 입력을 무시한다. q는 Qualifier이며 V0는 규칙 자체의 판정이다.

Alpha와 N은 생략하거나 0이면 1을 사용한다. 음수와 비유한 값은 오류다. 비순환은 V를 바로 쓴다. 순환은 V0에서 시작해 직전 회차의 값으로 V_next를 동시에 계산한다. 시간 간격과 시정수의 비는 1이다. 모든 규칙은 순환 밖의 유일한 주장에 도달해야 한다.

상호 반박도 기존 `Attacks`로 연결한다. 아래에서 B와 C는 한 번씩 실행되고, 두 판정의 수치만 반복 갱신한다. 최종 판정과 근거는 A에 속한다. 각 순환 묶음은 최대 4,096회까지 갱신한다. 수렴하지 않으면 오류를 반환하며 기존 판정 기록을 덮어쓰지 않는다.

```go
g := toulmin.NewGraph("advance")
a := g.Rule(hasFreeSpace)
b := g.Counter(hasObstacle)
c := g.Counter(isFalseDetection)
b.Attacks(a)
c.Attacks(b)
b.Attacks(c)
verdict, evidence, trace, err := g.EvaluateTrace(ctx, toulmin.EvalOption{Method: toulmin.Recursive})
```

현재 판정과 평형값 사이의 최대 오차가 1e-12 이하이면 종료한다. 4,096회 안에 수렴하지 않으면 해당 그래프는 오류를 반환한다. 특히 N이 1보다 크면 진동할 수 있다. 순환에 포함된 Except, Supersedes 간 순환, Run 하위 그래프의 실행 순환은 계속 금지한다. 순환 밖에서 들어오는 예외는 허용한다.

## Spec

spec 값은 `Spec` 인터페이스를 구현해야 한다:

```go
type Spec interface {
    SpecName() string
    Validate() error
}
```

같은 함수 + 다른 spec = 다른 규칙. 클로저 팩토리 없이 규칙을 재사용한다:

```go
g := toulmin.NewGraph("access")
admin  := g.Rule(isInRole).With(&RoleSpec{Role: "admin"})
editor := g.Rule(isInRole).With(&RoleSpec{Role: "editor"}).Qualifier(0.8)
```

spec이 `nil`이면 규칙에 판정 기준이 필요 없다는 뜻이다. Spec 구조체에 func 필드는 금지된다 — `Validate()`가 이를 거부한다.

## Trace

`EvalOption{Trace: true}`로 각 규칙의 판정 근거를 추적한다:

```go
ctx := toulmin.NewContext()
verdict, evidence, trace, err := g.EvaluateTrace(ctx)
for _, t := range trace {
    fmt.Printf("%s role=%s activated=%v level=%v excluded=%v evidence=%v\n",
        t.Name, t.Role, t.Activated, t.Level, t.Excluded, t.Evidence)
}
```

`Excluded`는 크리스프하게 배제(superseded)된 노드를 표시하고, `Level`은 그 크리스프 리포팅 레벨이다(위 참조). `Evidence`는 규칙 함수의 두 번째 반환값이다 — 위치·수량이 명시된 위반을 담으려면 `Fact{Where, Expected, Actual}`를 반환하고 하류에서 `t.Evidence.(toulmin.Fact)`로 회수한다.

모더레이션 로그, 감사 추적, 디버깅 — 별도 로깅 없이 엔진이 제공한다.

## Run

`Evaluate`는 판정하고 반환만 한다 — 순수하고 멱등하다. `Run`은 먼저 판정한 뒤 **행동한다**:
전체 패스를 수행하고, **Active** 노드마다 핸들러를 하나 발화한다. 노드는 규칙이 적용되고
**우세**할 때(`activated && verdict > 0`) Active이며, 이벤트는 이 하나뿐이다. 다른 노드의
결과가 궁금하면 반환된 `trace`를 읽는다: `verdict > 0` 우세, `verdict <= 0` 패배,
`activated == false` 미적용.

```go
g.Rule(isAuthenticated).
    RunOn(func(self toulmin.TraceEntry, t toulmin.Trace) error {
        return audit(self)                  // self = 이 핸들러가 달린 자기 노드 (적용되어 우세)
    })

results, trace, err := g.Run(ctx)  // []EvalResult, Trace, error
```

핸들러는 등록 순서로 발화하며, 첫 핸들러 에러에서 `Run`이 멈춘다. 핸들러는 자기 노드의 entry인
`self`와 읽기 전용 `Trace` `t`를 받는다 — `t`는 `Run`이 반환하는 값과 동일하다 — `Trace` 메서드는
정확히 셋이다: `t.All()`(전 노드의 `TraceEntry`, 등록 순서), `t.Get(name)`(짧은 이름으로 한 노드
조회), `t.Ctx()`(이 Run의 컨텍스트). `self`는 첫 인자로 엔진이 직접 건넨다 — 자기 줄을 이름으로
다시 찾을 필요가 없다(entry 이름에 동적 접미사가 붙으면 `t.Get("X")` 자기-조회가 취약했다). 각 `TraceEntry`는 **Claim**(`Name`), **Ground**(`Ground` = ctx
그대로), **Backing**(`Backing`), **Verdict**를 노출하므로 별도 뷰 없이 감사·설명·gradient 임계값
판정이 가능하다. 공격자 직접 조회 API는 없다 — `t.All()[i].Verdict`로 추론한다. `ctx`는
가변(부수효과 전파)이고, trace가 판정 기록이다. trace를 JSON으로 내보낸다면 `ctx`(= `Ground`)에
직렬화 가능한 값만 담아야 한다.

### 실행 합성 (execution composition)

`rule.Run(g)`는 노드가 **Active**일 때 같은 ctx로 하위 그래프 `g`를 Run하도록 선언한다 —
그래프의 그래프. 판정은 `Attacks`와 `Supports`를 따라 *위로* 합성되고(verdict가 위로 흐른다), 실행은
`Run`을 따라 *아래로* 합성된다(하위 그래프의 verdict는 격리되고 에러만 전파된다). 실행 합성은
DAG여야 한다 — 사이클은 사전에 거부되고, 깊이는 64로 제한된다.

```go
order := g.Rule(orderPlaced)
order.RunOn(logOrder).Run(notifyGraph)   // Active order → notify 그래프 Run
```

`RunOn` 핸들러 + `Run(g)` 실행 합성은 Go, TypeScript, Python 포트 모두에서 제공된다.

## 테스트

`RunCases`로 테이블 드리븐 정책 테스트를 보일러플레이트 없이 작성한다:

```go
func TestAccessPolicy(t *testing.T) {
    g := buildAccessGraph()
    toulmin.RunCases(t, g, []toulmin.TestCase{
        {Name: "admin 허용",      Context: &Ctx{Role: "admin"},  Expect: toulmin.VerdictAbove(0)},
        {Name: "차단 IP 거부",     Context: &Ctx{IP: "blocked"},  Expect: toulmin.VerdictAtMost(0)},
        {Name: "미인증 거부",      Context: &Ctx{User: nil},      Expect: toulmin.NoResult},
        {Name: "부분 재정의",      Context: &Ctx{Role: "editor"}, Expect: toulmin.VerdictBetween(0, 0.5)},
    })
}
```

| Expectation | 조건 |
|---|---|
| `VerdictAbove(v)` | verdict > v |
| `VerdictAtMost(v)` | verdict <= v |
| `VerdictBetween(lo, hi)` | lo < verdict <= hi |
| `NoResult` | 활성 warrant 없음 |

## CLI

```bash
toulmin evaluate    # 예시 실행
```

## 프레임워크 패키지

코어 위에 도메인별 프레임워크를 제공한다. 규칙 함수와 래퍼가 미리 구현되어 있다.

| 패키지 | 도메인 | 핵심 API |
|---|---|---|
| `pkg/toulmin` | 코어 엔진 | `Graph`, `EvalOption` |
| `tangostd/policy` | 접근 제어 (인증, 인가, IP, Rate limit) | `Guard` (net/http 미들웨어) |
| `tangostd/state` | 상태 전이 (FSM) | `Machine.Can`, `Mermaid()` |
| `tangostd/approve` | 다단계 결재 | `Flow.Evaluate` |
| `tangostd/price` | 할인 판정 (쿠폰, 멤버십) | `Pricer.Evaluate` |
| `tangostd/feature` | 피처 플래그 (롤아웃, 토글) | `Flags.IsEnabled` |
| `tangostd/moderate` | 콘텐츠 모더레이션 (혐오, 스팸) | `Moderator.Review` |

프레임워크 패키지와 TANGO 런타임 패키지(auth, cache, response, queue 등)는 별도 저장소 [github.com/toulminhq/tangostd](https://github.com/toulminhq/tangostd)에 있고 `github.com/toulminhq/tangostd/<패키지>`로 import한다. 이 저장소에는 코어 `pkg/toulmin`만 남아 있다.

프레임워크 없이 코어만 써도 된다. [toulmin 색인](https://github.com/toulminhq/toulmin/blob/main/README.ko.md)의 킬러 예제처럼 직접 규칙 함수를 작성하는 게 가장 유연하다.

## TANGEUL

이 엔진 위에 컴파일되는 마크다운 정책 언어 TANGEUL(파서·검증기·코드 생성·effect 분석·saga 런타임·`tango` CLI)은 별도 저장소에 있다: [github.com/toulminhq/tango](https://github.com/toulminhq/tango).

## 이름

이 프로젝트는 철학자 스티븐 툴민(Stephen Toulmin, 1922–2009)의 논증 모델을 구현하며, 이름도 그 모델에서 따왔다. 툴민 본인, 유족, 관련 기관과 관계가 없고 그들의 승인이나 후원을 받지 않은 독립 프로젝트다.

## 라이선스

MIT — [`LICENSE`](LICENSE)와 [`NOTICE`](NOTICE) 참조.
