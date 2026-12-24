# tangine — TypeScript

[tangine](https://github.com/tangine/tangine)(Toulmin 논증 모델 기반 규칙 엔진)의 TypeScript 포트다. npm에는 `tangine`으로 배포한다. 규칙은 함수다. 예외는 그래프 엣지다.

모든 포트가 공유하는 개념(defeats graph, verdict, 등급 규칙, 공격 강도, Run)은 [tangine 저장소 README](https://github.com/tangine/tangine/blob/main/README.ko.md)에 있다. 이 README는 TypeScript API를 다룬다.

## 설치

```bash
npm install .
```

## 빠른 시작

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

const limited  = g.counter(isRateLimited)    // 화요일: Rate limiting
limited.attacks(auth)
const premium  = g.except(isPremiumUser)     // 수요일: 프리미엄 면제
premium.attacks(limited)
const incident = g.counter(isIncidentMode)   // 목요일: 장애 대응 제한
incident.attacks(premium)

const [verdict, evidence] = g.evaluate(newContext())
// verdict > 0: 허용
```

## 판정 기록

그래프 하나는 논증 하나다. `evaluate(ctx, opt)`는 `[verdict, evidence]`를 반환하고 `evaluateTrace(ctx, opt)`는 세 번째 항목에 이번 호출의 추적을 반환한다. 비활성 결론도 -1과 근거를 돌려준다. 성공하면 `ctx.get("judgments")`의 그래프 이름 아래에 `{ verdict, results }`를 기록한다. `results`에는 최종 주장 하나의 상세 정보와 요청한 추적이 들어간다. 오류가 발생하면 예외를 던지며 앞선 기록을 유지한다. `run`은 별도 실행 API다.

`MapContext`는 `judgments`에 대한 직접 쓰기를 무시하고 출력 명세는 해당 경로를 거부한다. 기록과 결과 배열은 읽기 전용이다. 호스트가 반환한 근거 객체와 명세는 참조를 공유한다. 사용자 정의 맥락은 엔진의 `set("judgments", records)` 호출을 저장해야 한다.

## 규칙 함수

```typescript
// 수 v ∈ [-1, +1] 또는 boolean (true → +1, false → -1)
const fn: RuleFunc = (ctx, specs) => [number | boolean, unknown]
```

- `ctx` = get/set 기반의 요청별 컨텍스트 (사용자, IP, 컨텍스트)
- `specs` = 그래프 선언 시 `.with()`로 설정되는 판정 기준
- 반환 = `[판정 결과, 증거]`. 증거는 도메인별 자유 타입.

```typescript
const isInRole: RuleFunc = (ctx, specs) => {
    const user = ctx.get("user")
    if (!user) return [false, null]
    const role = (specs[0] as RoleSpec).role
    return [user.role === role, user.role]
}
```

수도 boolean도 아닌 반환값(`undefined`)은 "거짓"이 아니라 오류다.

## 등급 규칙, 예외, 공격 강도

| | TypeScript |
|---|---|
| 등급 규칙 | `[number, unknown]` |
| 공격·지지 강도 | `attacks(t, f)`, `supports(t, f)` |
| 적용도 | `EvalResult.applicability` |
| 규칙 자체의 v | `TraceEntry.ruleVerdict` |
| 잘못된 force | `evaluate`·`run` 때 예외 |
| 잘못된 qualifier | 선언 때 예외 |
| 잘못된 규칙 verdict | 오류 |

`supersedes(target)`가 크리스프 배제다. 의미론은 [tangine 색인](https://github.com/tangine/tangine/blob/main/README.ko.md#등급-규칙-예외-공격-강도)에 있다.

## API

| | TypeScript |
|---|---|
| 그래프 | `new Graph("name")` |
| rule / counter / except | `g.rule(fn)`, `g.counter(fn)`, `g.except(fn)` |
| 공격 | `r.attacks(t)`, `r.attacks(t, f)` |
| 지지 | `r.supports(t)`, `r.supports(t, f)` |
| 크리스프 배제 | `r.supersedes(t)` |
| spec / qualifier | `r.with(spec)`, `r.qualifier(q)` |
| 노드 핸들러 / 실행 합성 | `r.runOn(h)`, `r.run(sub)` |
| 평가 / Run | `g.evaluate(ctx, opt)`, `g.run(ctx, opt)` |
| 컨텍스트 | `newContext()` |
| 기대값 | `verdictAbove(v)`, `verdictAtMost(v)`, `verdictBetween(lo, hi)`, `noResult` |

`EvalOption`은 `method`, `alpha`, `n`, `trace`, `duration`을 받는다. `NodeHandler`는 `(self: TraceEntry, t: Trace) => void`이고 `t`는 `all()`, `get(name)`, `ctx()`를 제공한다.

### 순환 반박과 정규화

기본 `EvalMethod.Matrix`는 DAG만 허용한다. `evaluate`와 `run`에서 `{ method: EvalMethod.Recursive, alpha: 1.5, n: 2 }`를 전달하면 지지·반박 순환(자기 반박과 상호 반박 포함)을 평가할 수 있다. 모든 규칙은 지지·공격 간선을 따라 순환 밖의 단 하나의 일반 규칙에 도달해야 한다.

두 모드 모두 판정을 션팅(shunting) 평형식으로 계산한다.

```
z       = max(0, 출발 노드의 verdict)
S       = Σ_지지 F · zⁿ
A       = Σ_반박 F · zⁿ
G       = Π_예외 (1 − F · z)
verdict = q · G · (1 + (alpha · v + S − A) / (alpha + S + A)) − 1
a_eff   = G · (alpha · (1 + v) / 2 + S) / (alpha + S)
```

`v`는 규칙 자체의 판정, `F`는 간선 강도, `q`는 qualifier, `a_eff`는 적용도다. verdict는 `[-1, +1]`로 자른다. 양의 판정만 신호로 전달된다. strict 노드는 들어오는 간선을 모두 무시하고 qualifier만 적용한다.

`alpha`와 `n`은 생략하거나 0이면 1로 처리한다. 음수와 비유한 값은 오류다. 두 옵션은 예외의 곱셈에 영향을 주지 않는다.

순환 안에서는 규칙 자체의 판정에서 시작해 직전 회차의 값으로 동시에 갱신한다. 매 회차 평형값까지 남은 차이의 `1 − exp(−(alpha + S + A))`만큼 이동한다. 이 차이가 최대 1e-12 이하이면 종료한다. 4,096회 안에 수렴하지 않으면 오류가 나며 해당 그래프의 핸들러를 실행하지 않는다. 예외가 참여한 순환, 우선권 순환, 실행 순환은 허용하지 않는다.

테이블 주도 러너는 없다. `TestCase` 타입과 기대값 헬퍼만 내보내며, 케이스를 도는 루프는 직접 작성한다.

## 빌드와 테스트

```bash
npm run build   # tsc
npm test        # vitest run
```

## 이름

이 프로젝트는 철학자 스티븐 툴민(Stephen Toulmin, 1922–2009)의 논증 모델을 구현한다. 툴민 본인, 유족, 관련 기관과 관계가 없고 그들의 승인이나 후원을 받지 않은 독립 프로젝트다.

## 라이선스

MIT — [`LICENSE`](LICENSE)와 [`NOTICE`](NOTICE) 참조.
