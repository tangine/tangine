# tangine (Rust 포트)

Toulmin 논증 모델 기반 규칙 엔진의 Rust 포트. **규칙은 함수, 예외는 그래프 간선이다.**
Go 코어([go/](https://github.com/tangine/tangine/tree/main/go)의 `pkg/tangine`), TypeScript([ts/](https://github.com/tangine/tangine/tree/main/ts)), Python([py/](https://github.com/tangine/tangine/tree/main/py)), C([c/](https://github.com/tangine/tangine/tree/main/c)) 포트와 동작을 일치시킨다.
모든 포트가 공유하는 개념과 다른 언어 포트 목록은 [tangine 저장소 README](https://github.com/tangine/tangine/blob/main/README.ko.md)에 있다.

verdict는 션팅(shunting) 평형식으로 계산하는 연속값 `[-1, +1]`이다:

```
p_j = max(0, v_j)
S = Σ_지지 F · p_jⁿ
A = Σ_반박 F · p_jⁿ
G = Π_예외 (1 − F · p_j)
u = (alpha · v + S − A) / (alpha + S + A)
verdict = q · G · (1 + u) − 1
a_eff = G · (alpha · (1 + v)/2 + S) / (alpha + S)
```

`+1.0` 확정 · `0.0` 미결 · `-1.0` 완전 반박. 이진값이 아니며 프레임워크가 해석한다
(예: 보안 `verdict ≤ 0` → deny). `v_j`는 입력 노드의 verdict, `F`는 간선 강도(기본 1),
`q`는 Qualifier다. 자세한 내용은 아래 [등급 규칙, 예외, 공격 강도](#등급-규칙-예외-공격-강도)를 본다.

## 빌드

```bash
cargo build
cargo test
cargo clippy --all-targets -- -D warnings
cargo fmt --check
```

- Rust 2021 에디션, 외부 의존성은 `yaml-rust2` 하나다(`parse_usage`의 YAML 읽기).
- 크레이트 이름은 다른 포트와 같은 `tangine`이다.

## 사용

crates.io에는 아직 올리지 않았다. git 의존성으로 쓴다:

```toml
[dependencies]
tangine = { git = "https://github.com/tangine/tangine" }
```

## Quick start — access control

킬러 예제(접근 제어)를 Rust로. 규칙 함수 3개 + 그래프 구성 + evaluate + 결과 출력.

```rust
use std::any::Any;
use std::error::Error;
use std::rc::Rc;

use tangine::{Context, Graph, MapContext, Spec};

type Out = Result<(bool, Option<Rc<dyn Any>>), Box<dyn Error>>;

fn ip(ctx: &dyn Context) -> Option<&'static str> {
    ctx.get("ip").and_then(|v| v.downcast_ref::<&'static str>().copied())
}

// 규칙 = 함수. 각 함수(클로저 리터럴)는 타입이 달라 서로 다른 규칙이다.
fn is_authenticated(ctx: &dyn Context, _: &[Rc<dyn Spec>]) -> Out {
    Ok((ctx.get("user").is_some(), None))
}
fn is_ip_blocked(ctx: &dyn Context, _: &[Rc<dyn Spec>]) -> Out {
    Ok((matches!(ip(ctx), Some("6.6.6.6" | "10.6.6.6")), None))
}
fn is_internal_ip(ctx: &dyn Context, _: &[Rc<dyn Spec>]) -> Out {
    Ok((ip(ctx).is_some_and(|ip| ip.starts_with("10.")), None))
}

fn main() -> Result<(), tangine::Error> {
    let g = Graph::new("api:access");
    let auth = g.rule(is_authenticated)?;
    let blocked = g.counter(is_ip_blocked)?;
    let exempt = g.except(is_internal_ip)?;
    blocked.attacks(&auth)?; // 차단 IP가 인증을 공격
    exempt.attacks(&blocked)?; // 내부 IP가 차단을 무력화 (예외의 예외)

    let ctx: Rc<dyn Context> = Rc::new(MapContext::new());
    ctx.set("user", Rc::new("alice"));
    ctx.set("ip", Rc::new("10.6.6.6")); // 차단 + 내부 → except가 차단을 게이트

    let (verdict, evidence) = g.evaluate(&ctx, None)?;
    println!("verdict={:+.3}", verdict); // +1.000 → allow
    Ok(())
}
```

요청이 진화해도 매번 2줄 추가일 뿐 구조는 그대로다.
`blocked.attacks(&auth)`, `exempt.attacks(&blocked)` — 예외의 예외가 간선 하나다.
완전히 해당하는 예외는 차단 규칙의 적용도를 0으로 만들므로 인증 verdict는 `+1`로 돌아온다.

## 등급 규칙, 예외, 공격 강도

Go 코어와 같은 의미론이다. 규칙 함수는 예/아니오 대신 **얼마나 해당하는지**를 낼 수 있다.

### 규칙 함수 — `RuleFunc<V>`

```rust,ignore
Fn(&dyn Context, &[Rc<dyn Spec>]) -> Result<(V, Option<Rc<dyn Any>>), Box<dyn Error>>
// V = f64 (verdict) 또는 bool (옛 시그니처 호환)
```

| verdict | 의미 |
|---|---|
| `+1.0` | 완전히 해당 (bool 규칙의 `true`) |
| `0.0` | **반쯤 해당** |
| `-1.0` | 해당 없음 (bool 규칙의 `false`) |

**해당 없음은 0이 아니라 −1이다. 0은 '반쯤 해당'이다.** bool 습관대로 "아니오"를
`0.0`으로 내면 규칙이 꺼지지 않는다. 적용도 0.5로 `activated`인 채 남고, 들어오는
간선도 평가되고, 결론이면 verdict가 -1이 아니라 0에서 출발하고, 배제자면 대상을 배제한다.
(받는 지지가 없으면 지지·반박·예외로 내보내는 신호는 0과 -1이 똑같이 0이다.) **엔진은 이 실수를 검출하지 못한다 —
0은 합법적인 값이므로 사용자가 알아서 조심해야 한다.** 해당하지 않으면 `-1.0`을 낸다.

- `v`는 `[-1, +1]` 안이어야 한다. NaN이나 범위 밖 값(±inf 포함)이면 평가가 멈추고
  `ErrorKind::Rule` 오류 `rule "<id>": rule verdict <v> out of range [-1, 1]`을 돌려준다
  (규칙 함수가 `Err`를 돌려준 경우와 같은 종류이며, 그때는 `source()`가 원래 오류다).
- 자체 판정이 −1보다 크거나 양의 지지가 들어오면 활성화된다.
- `TraceEntry::rule_verdict`에 규칙 자신의 `v`가 남는다(실행되지 않은 노드는 `-1`).
- `EvalResult::applicability`는 warrant의 `a_eff`(위)다.
- `f64` 규칙과 `bool` 규칙은 한 그래프에 섞어 쓸 수 있다.

### 지지와 반박, 예외

- 지지는 `source.supports(&target)?` 또는 `source.supports_with_force(&target, f)?`로 연결한다.
  양의 판정만 지지 합 `S`에 들어간다.
- **반박**(`g.counter`, 그리고 예외가 아닌 모든 공격자)은 결론에 맞서는 주장이다.
  양의 판정만 반박 합 `A`에 들어간다.
- **예외**(`g.except`, `Strength::Defeater`)는 "이 경우엔 규칙이 적용되지 않는다"는 말이다.
  분모에 더하지 않고 대상의 적용도를 곱셈으로 깎는다. 완전히 해당하는 예외 하나면 대상은
  `-1`이 된다. 판정이 0.5인 예외 셋이면 적용도가 0.5³ = 0.125만 남는다.
- `Strength::Strict` 노드는 지지와 반박, 예외를 모두 무시한다.

### 공격 강도 — `attacks_with_force`

```rust,ignore
blocked.attacks(&auth)?;                    // F = 1
hint.attacks_with_force(&auth, 0.3)?;       // 약한 반박
partial.attacks_with_force(&rule, 0.5)?;    // 적용도를 최대 절반만 깎는 예외
```

`F ∈ [0, 1]`은 지지와 반박 항, 예외 게이트에 곱해진다. NaN이거나 범위 밖이면 간선을 추가하지
않고 `ErrorKind::InvalidArg` 오류(`tangine: force must be between 0.0 and 1.0`)를 돌려준다.
다른 그래프의 규칙을 공격해도 `ErrorKind::InvalidArg`다(C 포트와 같다).

### 순환 반박과 정규화

기본 `EvalMethod::Matrix`는 순환을 거부한다. 아래 옵션을 `evaluate`, `evaluate_ref`, `run`에 전달하면 지지·반박 순환을 허용한다.

```rust
use tangine::{EvalMethod, EvalOption};
let opt = EvalOption {
    method: EvalMethod::Recursive,
    alpha: 1.5,
    n: 2.0,
    ..Default::default()
};
```

양의 판정만 전달한다. `alpha`는 자체 판정 가중치이고 `n`은 지지와 반박에 적용할 지수다. 각 옵션은 0이나 생략 시 1이며 음수와 비유한 값은 `InvalidArg`다. 필드 전체를 나열하던 코드에는 새 필드를 추가하거나 `..Default::default()`를 사용한다. 실수 필드가 추가되어 옵션은 `PartialEq`만 지원한다.

순환 강연결요소 내부의 초기값은 각 규칙의 판정이다. 매 회차 직전 값을 읽어 동시에 갱신하며 규칙 함수와 핸들러는 회차마다 호출하지 않는다. 평형값과 직전 값의 차이에 `1 − exp(−(alpha + S + A))`를 곱해 직전 값에 더한다. 곱하기 전 차이의 최대 절댓값이 1e-12 이하면 종료한다. 4,096회 내에 수렴하지 않거나 예외가 순환에 참여하면 `ErrorKind::Cycle`을 반환한다. 각 순환 묶음은 지지·공격 간선을 통해 유일한 최종 일반 규칙에 도달해야 한다. Supersedes와 실행 합성의 순환은 계속 금지한다.

### 판정 기록

`evaluate`와 `evaluate_ref`는 단일 `(verdict, evidence)`를 반환한다. `evaluate_trace`는 같은 평가의 추적을 세 번째 값으로 돌려준다. 빈 그래프와 독립 결론이 여럿인 그래프는 오류다. 평가에 성공하면 현재 맥락의
`judgments` 맵에 그래프 이름을 키로 저장한다. 같은 이름으로 다시 평가하면
해당 항목을 교체한다. 평가 오류와 `run`은 기록하지 않는다.

각 항목은 `HashMap<String, Rc<dyn Any>>`다. `verdict`는 최종 일반 규칙의 판정값이다. 비활성 결론도 −1과 근거를 반환한다. `results`는 결론 한 건을 담은
`Vec<EvalResult>`다. 이름과 판정값, 증거 및 요청한 추적을 보존한다.
증거는 원래의 `Rc`를 공유한다. 반복 항목에서 평가한 결과는 그 항목의
맥락에만 남는다.

`MapContext`는 `judgments`에 대한 직접 쓰기를 무시하고 `OutSpec`은
이 경로를 거부한다. 독립형 사용자 맥락은 일반 `get`과 `set`을 통해 기록을
받는다. `MapContext`에 위임하는 구현은 `Context::judgment_context`에서
로컬 맵을 반환해야 엔진이 읽기 전용 기록을 갱신할 수 있다.

### 목록 전체와 일부 판정

`g.rule(score)?.all("xs", "x")?`는 항목별 판정의 최솟값을,
`g.rule(score)?.any("xs", "x")?`는 최댓값을 사용한다. 빈 목록은 각각 +1과 −1이다.
결론이 정해져도 뒤의 항목을 계속 검사한다. 오류에는 항목 번호가 붙고,
증거에는 `Vec<EvalResult>`로 각 항목의 원래 판정과 증거가 남는다.
항목 맥락에서 상위 값을 읽을 수 있고 쓰기는 항목 범위에만 남는다.
규칙 안에서 하위 그래프를 판정할 때는 `graph.evaluate_ref(ctx, None)?`로
현재 맥락을 빌린다.

기본형·문자열 벡터, `Vec<HashMap<String, Rc<dyn Any>>>`와
`Vec<Rc<dyn Any>>`를 지원한다. 사용자 구조체나 배열은 원소를
`Rc<dyn Any>`로 감싼 벡터로 변환해서 전달한다.

### Qualifier

`rule.qualifier(q)`는 `q ∈ [0, 1]`만 받고 NaN·범위 밖이면 `ErrorKind::InvalidArg`
(`tangine: qualifier must be between 0.0 and 1.0`)다.

## 배제 — `supersedes`

```rust,ignore
vip.supersedes(&general)?;   // vip의 a_eff > 0이면 general을 집계에서 배제
```

`attacks`와 달리 평형식에 들어가지 않는 크리스프 우선권이다. 배제자의 적용도
`a_eff`가 0보다 크면 대상의 `TraceEntry::excluded`가
`true`가 된다(보고 전용, 대상 verdict는 그대로). 지지와 예외 게이트는 반영하고 반박은 반영하지 않으며,
`Strength::Strict` 배제자는 `a_eff = (v+1)/2`다. a_eff가 일부만 남아도 전부 배제한다.

- VIP 할인이 일반 할인을 배제할 때 "정지된 VIP" 예외가 VIP 할인을 완전히 막으면(a_eff 0)
  일반 할인은 배제되지 않는다. 예외 force가 0.5면(a_eff 0.5) 배제된다. 반박은 배제를 풀지 않는다.
- 배제된 노드도 자기 배제권을 유지한다(x ⊐ y ⊐ z에서 y가 배제돼도 z는 배제된다).
- supersede 간선 순환은 `ErrorKind::Cycle`(`tangine: supersede cycle detected at …`).
- Run trace와 Evaluate trace(`EvalOption::trace`, 워런트별) 모두 `excluded`를 채운다.

## Rust 규약

다른 포트에는 없는, Rust 포트를 쓰기 위한 규약이다.

### 오류 처리 — `Result<_, tangine::Error>`

- 등록(`g.rule/counter/except`), 간선(`attacks`, `attacks_with_force`, `supports`, `supports_with_force`, `supersedes`),
  검증이 있는 빌더(`with_spec`, `qualifier`), `evaluate`, `run`은 `Result`를 돌려준다.
  잘못된 인자는 선언하는 그 자리에서 실패한다(C 포트처럼 지연 래치하지 않는다).
- `Error::kind()`는 C 포트 상태 코드에 대응하는 `ErrorKind`(`InvalidArg`, `Duplicate`, `Cycle`,
  `Rule`, `Handler`, `RunCycle`, `RunDepth`)다. `Display`는 다른 포트와 같은 메시지이고,
  `source()`는 원인 사슬(규칙 함수·핸들러 오류, 하위 그래프 Run 오류)이다.

### 규칙 정체성 — 함수 타입

규칙 정체성은 함수의 **타입**(`TypeId`)이다. ID는 `<타입 이름>_<N>`이고 짧은 이름은 마지막 `::` 뒤다.

- 함수 항목과 클로저 리터럴은 저마다 타입이 달라서 서로 다른 규칙이다.
- 최종 규칙 ID가 중복되면 평가 전에 `ErrorKind::Duplicate`를 반환한다.
- 한 팩토리 함수가 만든 클로저들은 타입이 같으므로 같은 함수로 본다. 다른 기준으로 재사용하려면
  `with_spec(spec)`으로 구분한다(C의 `user_data`·`tangine_rule_with`와 같은 역할).
- `fn` 포인터(`fn(...) -> ...` 타입)로 바꿔 넘기면 모든 함수가 같은 타입이 되므로 쓰지 않는다.

### Spec

`Spec`은 `Debug`를 요구하는 트레이트다(`spec_name`, `validate`). 규칙 ID에는 `Debug` 출력이
정체성 문자열로 들어간다(Python `json.dumps(__dict__)`, TS `JSON.stringify`, C `id()` 대응).
`with_spec`은 `validate`가 실패하면 spec을 붙이지 않고 `ErrorKind::InvalidArg`를 돌려준다.

### 공유와 스레드

`Graph`·`Rule`은 `Rc` 핸들이라 복제하면 같은 그래프를 가리킨다. `Context`의 `set`은 `&self`를
받으므로(내부 가변성) Run 핸들러가 `trace.ctx()`로 값을 쓸 수 있다. 단일 스레드 가정이다
(`Send`/`Sync`가 아니다. Go 코어도 그래프를 동시에 고치지 않는다).

## Run / RunOn — 판단 후 행동

`g.evaluate`는 판단만 하고 반환한다(순수·멱등). `g.run`은 먼저 full pass로
판단한 뒤, **Active** 노드마다 핸들러를 발화한다. 노드는 `activated && verdict > 0`일 때만
Active다 — 그것이 유일한 이벤트다. `activated`는 규칙 자신의 `v > -1` 또는 유효한 지지 `S > 0`을 뜻한다.

```rust,ignore
let r = g
    .rule(is_authenticated)?
    .run_on(|e: &TraceEntry, _t: &Trace| -> Result<(), Box<dyn Error>> {
        println!("fired: {} (verdict={:+.3})", e.name, e.verdict);
        Ok(()) // Err면 Run이 ErrorKind::Handler로 중단
    })
    .run(&notify_subgraph); // Active → 하위 그래프 Run (실행 합성)

let rr = g.run(&ctx, None)?;
for e in rr.trace.all() { /* 전 노드, 등록 순서 */ }
// rr.trace.get(name), rr.trace.ctx()로도 조회
```

- 핸들러는 등록 순서로 발화하며 첫 오류에서 Run이 중단된다
  (`run_on "<name>": <원인>`, 하위 그래프 오류는 `run "<name>" → "<sub>": <원인>`).
- 각 `TraceEntry`는 **Claim**(`name`) · **Ground**(`ground` = ctx 그대로) ·
  **Backing**(`specs`) · **Verdict**와 규칙 자신의 `rule_verdict`를 노출한다 — 별도 뷰 없이
  감사/설명이 가능하다.
- 실행 합성: `rule.run(&sub)`은 Active 노드에서 하위 그래프 `sub`를 같은 ctx로 Run한다.
  판단은 `attacks`로 위로, 실행은 `run`으로 아래로 합성된다. 하위 그래프 verdict는 격리(즉시
  폐기)되고 **오류만** 전파된다. 실행 합성은 DAG여야 하며 순환은 `ErrorKind::RunCycle`,
  깊이는 64로 제한(`ErrorKind::RunDepth`)된다.
- Run은 `EvalOption`의 `trace`·`duration`을 강제로 끈다.

## 테스트 헬퍼 — 기대값

```rust,ignore
let cases = vec![
    TestCase { name: "authed normal".into(), context: Some(authed), option: EvalOption::default(), expect: verdict_above(0.0) },
    TestCase { name: "anonymous".into(),     context: None,         option: EvalOption::default(), expect: no_result() },
];
for c in &cases {
    let ctx = c.context.clone().unwrap_or_else(|| Rc::new(MapContext::new()));
    let results = g.run(&ctx, Some(&c.option))?.results;
    (c.expect)(&results).map_err(|why| format!("[{}] {why}", c.name))?;
}
```

`TestCase` 타입과 기대값 헬퍼만 있고, 케이스를 도는 루프는 사용자가 직접 작성한다(TS·Python과 같다).
`Expectation`은 `Box<dyn Fn(&[EvalResult]) -> Result<(), String>>`이며 첫 결과를 본다.

| 기대값 | 조건 |
|---|---|
| `verdict_above(v)` | verdict > v |
| `verdict_at_most(v)` | verdict ≤ v |
| `verdict_between(lo, hi)` | lo < verdict ≤ hi |
| `no_result()` | 결과 0건 |

## 5개 포트 API 대응표

| Go | TypeScript | Python | C | Rust |
|---|---|---|---|---|
| `tangine.NewGraph("name")` | `new Graph("name")` | `Graph("name")` | `tangine_graph_create("name")` | `Graph::new("name")` |
| `g.Rule(fn)` | `g.rule(fn)` | `g.rule(fn)` | `tangine_graph_rule(g, fn, ud)` | `g.rule(f)?` |
| `g.Counter(fn)` | `g.counter(fn)` | `g.counter(fn)` | `tangine_graph_counter(g, fn, ud)` | `g.counter(f)?` |
| `g.Except(fn)` | `g.except(fn)` | `g.except_(fn)` | `tangine_graph_except(g, fn, ud)` | `g.except(f)?` |
| `r.Attacks(t)` | `r.attacks(t)` | `r.attacks(t)` | `tangine_rule_attacks(r, t)` | `r.attacks(&t)?` |
| `r.Attacks(t, f)` | `r.attacks(t, f)` | `r.attacks(t, force=f)` | `tangine_rule_attacks_with_force(r, t, f)` | `r.attacks_with_force(&t, f)?` |
| `r.Supports(t)` | `r.supports(t)` | `r.supports(t)` | `tangine_rule_supports(r, t)` | `r.supports(&t)?` |
| `r.Supports(t, f)` | `r.supports(t, f)` | `r.supports(t, force=f)` | `tangine_rule_supports_with_force(r, t, f)` | `r.supports_with_force(&t, f)?` |
| `r.Supersedes(t)` | `r.supersedes(t)` | `r.supersedes(t)` | `tangine_rule_supersedes(r, t)` | `r.supersedes(&t)?` |
| `r.With(spec)` | `r.with(spec)` | `r.with_spec(spec)` | `tangine_rule_with(r, spec)` | `r.with_spec(spec)?` |
| `r.Qualifier(q)` | `r.qualifier(q)` | `r.qualifier(q)` | `tangine_rule_qualifier(r, q)` | `r.qualifier(q)?` |
| `r.RunOn(h)` | `r.runOn(h)` | `r.run_on(h)` | `tangine_rule_run_on(r, h, ud)` | `r.run_on(h)` |
| `r.Run(sub)` | `r.run(sub)` | `r.run(sub)` | `tangine_rule_run(r, sub)` | `r.run(&sub)` |
| (없음) | `r.id` | `r.id` | `tangine_rule_id(r)` | `r.id()` |
| `g.Evaluate(ctx, opt)` | `g.evaluate(ctx, opt)` | `g.evaluate(ctx, opt)` | `tangine_graph_evaluate(g, ctx, opt, &res)` | `g.evaluate(&ctx, opt)?` |
| `g.Run(ctx, opt)` | `g.run(ctx, opt)` | `g.run(ctx, opt)` | `tangine_graph_run(g, ctx, opt, &rr)` | `g.run(&ctx, opt)?` |
| `tangine.NewContext()` | `newContext()` | `MapContext()` | `tangine_map_context_create()` | `MapContext::new()` |
| `specs.Find(n)` | `findSpec(specs, n)` | `find_spec(specs, n)` | `tangine_find_spec(specs, len, n)` | `find_spec(&specs, n)` |
| `tangine.VerdictAbove(v)` | `verdictAbove(v)` | `verdict_above(v)` | `tangine_verdict_above(v)` | `verdict_above(v)` |
| `tangine.NoResult` | `noResult` | `no_result` | `tangine_no_result()` | `no_result()` |
| `tangine.RunCases(t, g, cs)` | `TestCase` 타입만 | `TestCase` 타입만 | `tangine_run_cases(g, cs, n, buf, len)` | `TestCase` 타입만 |
| (GC) | (GC) | (GC) | `tangine_*_destroy` 쌍 | (소유권, `Drop`) |

## 5개 포트 동작 일치 검증표

| 시나리오 | Go | TS | Python | C | Rust |
|---|---|---|---|---|---|
| 단일 warrant | 1.0 | 1.0 | 1.0 | 1.0 | 1.0 |
| warrant + counter | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 |
| 보상 체인 (W←R←D, 예외 게이트) | 1.0 | 1.0 | 1.0 | 1.0 | 1.0 |
| 보상 체인, 예외 강도 0.5 | 1 | 1 | 1 | 1 | 1 |
| qualifier 0.0 | -1.0 | -1.0 | -1.0 | -1.0 | -1.0 |
| 비활성 규칙 | −1 | −1 | −1 | −1 | −1 |
| 기본 모드의 defeats 순환 | error | throw | raise | `TANGINE_ERR_CYCLE` | `ErrorKind::Cycle` |
| run 순환 / 깊이 초과 | error | throw | raise | `TANGINE_ERR_RUN_CYCLE` / `TANGINE_ERR_RUN_DEPTH` | `ErrorKind::RunCycle` / `ErrorKind::RunDepth` |
| Run: Active만 발화, 핸들러→하위그래프, verdict 격리 | 동일 | 동일 | 동일 | 동일 | 동일 |

검증표의 값은 `tests/`의 시험(Python·TS·C 포트 시험을 옮긴 것)이 같은 허용 오차로 확인한다.

## 공개 API 표면

| 분류 | 심볼 |
|---|---|
| 오류 | `Error`, `ErrorKind` |
| Context | `Context`(트레이트), `MapContext` |
| Spec | `Spec`(트레이트), `find_spec` |
| 타입 | `Strength`, `EvalMethod`, `EvalOption`, `EvalResult`, `TraceEntry` |
| Graph | `Graph::new`, `rule`, `counter`, `except`, `evaluate`, `evaluate_ref`, `evaluate_trace`, `run` |
| 규칙 함수 | `RuleFunc<V>`, `IntoVerdict`(`f64`, `bool`) |
| Rule 빌더 | `attacks`, `attacks_with_force`, `supports`, `supports_with_force`, `supersedes`, `all`, `any`, `with_spec`, `qualifier`, `run_on`, `run`, `id` |
| Run | `RunResult`, `Trace`(`all`/`get`/`ctx`), `NodeHandler` |
| 테스트 | `Expectation`, `verdict_above/at_most/between`, `no_result`, `TestCase` |
| 입출력 spec | `InSpec`, `OutSpec`, `CtxRef`, `arg`, `opt_arg`, `specs_get`, `specs_set` |
| 함수 등록 | `Registry`(`validate`, `check`), `FuncEntry`, `Func`(`Rule`/`Do`), `RuleFn`, `DoFn`, `Usage`, `Param`, `parse_usage`, `WILDCARD_NAME` |
| 기타 | `Fact`, `StringListSpec`, `StringLister` |

입출력 spec·함수 등록 API는 Go `arg.go`·`in_spec.go`·`out_spec.go`·`registry.go`·`usage.go`를 옮긴 것으로, tangstd Rust 포트가 쓴다. Go `any` 값은 `Rc<dyn Any>`로 다루며 nil은 `()`, `map[string]any`는 `HashMap<String, Rc<dyn Any>>`, `[]any`는 `Vec<Rc<dyn Any>>`다. Go와 다른 점: `CtxRef` 경로 따라가기는 map만 지난다(구조체 필드 반사 없음). `Registry::check`는 함수 포인터에 이름이 없어 키를 snake_case로 바꿔 소스의 맨 위 `pub fn`과 대조한다.

## 이름

이 프로젝트는 철학자 스티븐 툴민(Stephen Toulmin, 1922–2009)의 논증 모델을 구현한다. 툴민 본인, 유족, 관련 기관과 관계가 없고 그들의 승인이나 후원을 받지 않은 독립 프로젝트다.

## License

MIT — [`LICENSE`](LICENSE) 참조.
