# tangine — Python

[tangine](https://github.com/tangine/tangine)(Toulmin 논증 모델 기반 규칙 엔진)의 Python 포트다. 패키지 이름은 `tangine`이다. 규칙은 함수다. 예외는 그래프 엣지다.

모든 포트가 공유하는 개념(defeats graph, verdict, 등급 규칙, 공격 강도, Run)은 [tangine 저장소 README](https://github.com/tangine/tangine/blob/main/README.ko.md)에 있다. 이 README는 Python API를 다룬다.

## 설치

```bash
pip install .
```

## 빠른 시작

```python
g = Graph("api:access")
auth    = g.rule(is_authenticated)
blocked = g.counter(is_ip_blocked)
exempt  = g.except_(is_internal_ip)
blocked.attacks(auth)
exempt.attacks(blocked)

verdict, evidence = g.evaluate(MapContext())
```

그래프는 단일 일반 결론을 가져야 한다. evaluate는 비활성 결론도 (-1, evidence)로 반환한다. evaluate_trace는 세 번째 값으로 추적 목록을 제공한다. 성공한 판정은 ctx.get("judgments")[그래프명]에 verdict와 단일 결론 상세 목록 results로 기록된다. 배선 오류는 규칙 실행 전에 예외를 발생시킨다.

## 규칙 함수

```python
# 실수 v ∈ [-1, +1] 또는 bool (True → +1, False → -1)
def fn(ctx: Context, specs: list[Spec]) -> tuple[float | bool, Any]: ...
```

- `ctx` = get/set 기반의 요청별 컨텍스트 (사용자, IP, 컨텍스트)
- `specs` = 그래프 선언 시 `.with_spec()`으로 설정되는 판정 기준
- 반환 = `(판정 결과, 증거)`. 증거는 도메인별 자유 타입.

수도 bool도 아닌 반환값(`None`)은 "거짓"이 아니라 오류다.

## 등급 규칙, 예외, 공격 강도

| | Python |
|---|---|
| 등급 규칙 | `(float, Any)` |
| 공격·지지 강도 | `attacks(t, force=f)`, `supports(t, force=f)` |
| 적용도 | `EvalResult.applicability` |
| 규칙 자체의 v | `TraceEntry.rule_verdict` |
| 잘못된 force·qualifier | `ValueError` |
| 잘못된 규칙 verdict | `RuntimeError` |

`supersedes(target)`가 크리스프 배제다. 의미론은 [tangine 색인](https://github.com/tangine/tangine/blob/main/README.ko.md#등급-규칙-예외-공격-강도)에 있다.

## API

| | Python |
|---|---|
| 그래프 | `Graph("name")` |
| rule / counter / except | `g.rule(fn)`, `g.counter(fn)`, `g.except_(fn)` |
| 공격 | `r.attacks(t)`, `r.attacks(t, force=f)` |
| 지지 | `r.supports(t)`, `r.supports(t, force=f)` |
| 크리스프 배제 | `r.supersedes(t)` |
| spec / qualifier | `r.with_spec(spec)`, `r.qualifier(q)` |
| 노드 핸들러 / 실행 합성 | `r.run_on(h)`, `r.run(sub)` |
| 평가 / Run | `g.evaluate(ctx, opt)`, `g.run(ctx, opt)` |
| 컨텍스트 | `MapContext()` |
| 기대값 | `verdict_above(v)`, `verdict_at_most(v)`, `verdict_between(lo, hi)`, `no_result` |
| 함수 입력 / 출력 | `InSpec`, `OutSpec`, `CtxRef`, `Specs.get/set/find`, `arg(ctx, specs, name, typ)`, `opt_arg(...)` |
| 함수 목록 | `Registry({name: FuncEntry(fn, usage)})`, `.validate()`, `.check(dir)`, `parse_usage`, `kind_of`, `WILDCARD_NAME` |

`EvalOption`은 `method`, `trace`, `duration`, `alpha`, `n`을 받는다. `NodeHandler`는 노드의 `TraceEntry`와 `Trace`를 받아 `h(self, t)`로 불리며, `t`는 `all()`, `get(name)`, `ctx()`를 제공한다.

기본 MATRIX는 순환을 거부한다. 아래 옵션으로 evaluate와 run에서 지지·반박 순환(자기 반박과 상호 반박 포함)을 허용한다. alpha와 n은 두 평가 방식에 모두 적용되며 생략하거나 0으로 지정하면 각각 1이다. 음수와 비유한 값은 거부한다.

두 방식 모두 판정을 션팅(shunting) 평형식으로 계산한다.

```
z       = max(0, 출발 노드의 verdict)
S       = Σ_지지 F · zⁿ
A       = Σ_반박 F · zⁿ
G       = Π_예외 (1 − F · z)
verdict = q · G · (1 + (alpha · v + S − A) / (alpha + S + A)) − 1
a_eff   = G · (alpha · (1 + v) / 2 + S) / (alpha + S)
```

`v`는 규칙 자체의 판정, `F`는 간선 강도, `q`는 qualifier, `a_eff`는 적용도다. verdict는 `[-1, +1]`로 자른다. 양의 판정만 신호로 전달된다. alpha와 n은 예외 게이트에 적용하지 않는다. strict 노드는 들어오는 간선을 모두 무시하고 qualifier만 적용한다.

순환 내부의 예외, 우선권 순환, 실행 순환은 계속 금지한다.

순환하는 강연결요소 내부에서만 규칙 자체의 판정에서 시작해 직전 회차의 값으로 동시에 갱신한다. 매 회차 평형값까지 남은 차이의 1 − exp(−(alpha + S + A))만큼 이동한다. 이 차이가 최대 1e-12 이하이면 종료하고 4096회 이내에 수렴하지 않으면 RuntimeError를 발생시킨다. 모든 순환은 순환 밖에 있는 단 하나의 일반 결론으로 이어져야 한다.

```python
from tangine import EvalMethod, EvalOption

opt = EvalOption(method=EvalMethod.RECURSIVE, alpha=1.5, n=2, trace=True)
verdict, evidence, trace = g.evaluate_trace(MapContext(), opt)
```


테이블 주도 러너는 없다. `TestCase` 타입과 기대값 헬퍼만 내보내며, 케이스를 도는 루프는 직접 작성한다.

## 텐서 평가 (선택)

`evaluate_tensor`는 같은 판정을 PyTorch로 그래프 전체에 한꺼번에 계산한다(`pip install .[torch]`. `import tangine`에는 torch가 필요 없다). 노드는 위상 순서로 놓고, `f_counter[..., i, j]`와 `f_except[..., i, j]`에 공격자 `j < i`가 대상 `i`를 공격하는 세기를 넣는다(대각선과 그 위는 오류). 앞쪽 배치 차원은 브로드캐스트되고 결과는 미분 가능하다.

```python
from tangine import evaluate_tensor
verdict, applicability = evaluate_tensor(v, q, f_counter, f_except)  # v [..., N], q [N], f_* [..., N, N]
```

공격자는 `Graph.evaluate`처럼 자신의 최종 판정 중 양의 값 `max(0, verdict)`로 기여한다(정확, 근사 없음). `by_level=True`는 서로 의존하지 않는 노드를 함께 계산하며 값은 같다. `alpha`와 `n`은 1로 고정이며, `supports`·순환·strict·`supersedes`·trace·`run`은 다루지 않는다.

## 이름

이 프로젝트는 철학자 스티븐 툴민(Stephen Toulmin, 1922–2009)의 논증 모델을 구현한다. 툴민 본인, 유족, 관련 기관과 관계가 없고 그들의 승인이나 후원을 받지 않은 독립 프로젝트다.

## 라이선스

MIT — [`LICENSE`](LICENSE)와 [`NOTICE`](NOTICE) 참조.

## 목록 판정

`g.rule(check).all("files", "file")`은 원소별 최솟값, `g.except_(blocked).any("files", "file").attacks(valid)`는 최댓값을 예외로 쓴다. 빈 목록의 결과는 각각 +1과 −1이다. 원소 맥락은 부모 키를 읽고 자체 영역에 쓴다. 근거에는 순서대로 원소별 결과가 담긴다.

## 판정 기록

평가에 성공하면 전달한 맥락의 `judgments[그래프 이름]`에 최신 결과를 남긴다. 읽기 전용 기록에는 결론의 `verdict`와 결론 근거 및 요청한 추적이 담긴 상세 기록 하나인 `results`가 있다. 실패해도 직전 성공 기록을 유지한다. `Run` 실행은 별개다. 근거 데이터는 호스트 소유이며 불변으로 다룬다.
