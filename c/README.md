# tangine (C 포트)

Toulmin 논증 모델 기반 규칙 엔진의 C11 포트. **규칙은 함수, 예외는 그래프 간선이다.**
Go 코어([go/](https://github.com/tangine/tangine/tree/main/go)의 `pkg/tangine`), TypeScript([ts/](https://github.com/tangine/tangine/tree/main/ts)), Python([py/](https://github.com/tangine/tangine/tree/main/py)) 포트와 동작을 일치시킨다.
모든 포트가 공유하는 개념과 다른 언어 포트 목록은 [tangine 저장소 README](https://github.com/tangine/tangine/blob/main/README.ko.md)에 있다.

verdict는 션팅(shunting) 평형식으로 계산하는 연속값 `[-1, +1]`이다.

```
x_j     = max(0, v_j)
S       = Σ_지지 F · x_j^n
A       = Σ_반박 F · x_j^n
G       = Π_예외 (1 − F · x_j)
a_eff   = G · (alpha · (1 + v)/2 + S) / (alpha + S)
verdict = q · G · (1 + (alpha · v + S − A)/(alpha + S + A)) − 1
```

`+1.0` 확정 · `0.0` 미결 · `-1.0` 완전 반박. 이진값이 아니며 프레임워크가 해석한다
(예: 보안 `verdict ≤ 0` → deny). `v_j`는 공격자의 verdict, `F`는 간선 강도(기본 1),
`q`는 Qualifier다. 자세한 내용은 아래 [등급 규칙, 예외, 공격 강도](#등급-규칙-예외-공격-강도-020)를 본다.

## 순환 반박과 정규화

한 그래프는 최종 일반 규칙 하나로 귀결되어야 한다. Run은 상위 규칙이나 핸들러를 호출하기 전에 연결된 모든 하위 그래프의 배선을 검사한다. tangine_graph_evaluate는 성공 시 단일 결론을 반환하고 tangine_graph_evaluate_trace는 해당 평가의 추적도 제공한다. 두 함수 모두 호출자가 tangine_eval_result_destroy로 결과를 해제한다.

기본값은 DAG 전용 `TANGINE_MATRIX`다. 지지·반박 순환(자기 반박과 상호 반박 포함)은 다음과 같이 허용한다.

```c
tangine_eval_option opt = {
    .method = TANGINE_RECURSIVE, .alpha = 1.5, .n = 2, .trace = true
};
tangine_eval_result *results = NULL;
tangine_status status = tangine_graph_evaluate(g, ctx, &opt, &results);
```

- 두 평가 방식에서 `alpha`와 `n`은 각각 유한한 양수이며 생략하거나 0으로 지정하면 1이다. 예외 게이트에는 적용하지 않는다. 그 밖의 값은 `TANGINE_ERR_INVALID_ARG`다.
- 순환 묶음 안에서만 규칙 자체의 판정값에서 시작해 직전 회차의 값으로 동시에 갱신한다. 매 회차 평형값까지 남은 차이의 `1 − exp(−(alpha + S + A))`만큼 이동한다. 최종 일반 규칙으로 이어지지 않는 순환은 거부한다. 상위 주장을 공격하는 묶음은 내부 근거로 사용한다.
- 평형값과 직전 값의 차이가 최대 1e-12 이하면 종료한다. 4,096회 안에 수렴하지 않거나 예외가 순환에 포함되면 `TANGINE_ERR_CYCLE`을 반환한다. 외부 예외는 허용한다. 배제 및 실행 순환 금지는 유지한다.
- `tangine_graph_run`에도 같은 옵션을 전달할 수 있다. 반복 중에는 규칙을 다시 호출하지 않으며 실행 핸들러는 수렴 후에만 호출한다.
- 옵션 구조체 크기가 변경되므로 라이브러리와 호출자를 함께 다시 빌드한다. 지정 초기화 또는 `{0}`으로 모든 필드를 초기화한다.

## 빌드

```bash
make build        # libtangine.a 생성
make test         # 자체 테스트 러너 빌드 후 실행
make example      # examples/quickstart.c 빌드 후 실행
make clean
```

- 표준 C11, 런타임 외부 의존성 0개 (libc + `strdup`/`clock_gettime`용 POSIX만 가정).
- 모든 `.c` 파일 최상단에 `#define _POSIX_C_SOURCE 200809L` 규약.
- 공개 심볼 접두사 `tangine_`, 비공개 내부 심볼 `tangine__`. 공개 헤더는 `include/tangine/tangine.h` 하나.

## 사용 / 링크

```c
#include <tangine/tangine.h>
```

정적 라이브러리를 직접 링크:

```bash
cc app.c -Itangine/c/include tangine/c/libtangine.a -lm -o app   # 이 저장소를 tangine/에 둔 경우
```

평가기가 `<math.h>`를 쓰므로 `-lm`이 필요하다(설치된 `tangine.pc`의 `Libs`에도 들어 있다).

## 배포 형태

C 생태계에는 npm/PyPI 같은 단일 레지스트리가 없으므로 세 가지를 지원한다:

1. **소스 vendoring (권장)** — 이 `c/` 폴더를 그대로 복사한다. 의존성이 0이라 별도 설정 없이
   `make build` 한 번이면 빌드된다. `src/*.c`를 자신의 빌드에 직접 넣어도 된다.
2. **`make install`** — 정적 라이브러리 + 헤더 + pkg-config 파일 설치.

   ```bash
   make install PREFIX=/usr/local                     # 시스템 설치 (권한 필요)
   make install PREFIX=/usr/local DESTDIR=/tmp/stage  # 스테이징 디렉토리로 검증

   # 설치 후 pkg-config로 플래그 조회 (-lm 포함)
   cc app.c $(pkg-config --cflags --libs tangine) -o app
   ```

   설치물: `$(PREFIX)/lib/libtangine.a`, `$(PREFIX)/include/tangine/tangine.h`,
   `$(PREFIX)/lib/pkgconfig/tangine.pc`.
3. (후속) 단일 파일 합본(amalgamation) — sqlite 스타일. 아직 미제공.

## Quick start — access control

킬러 예제(접근 제어)를 C로. 규칙 함수 3개 + 그래프 구성 + evaluate + 결과 출력.
전체 실행본은 [`examples/quickstart.c`](examples/quickstart.c)이며 `make example`로 실행된다.

```c
#include <tangine/tangine.h>
#include <stdio.h>
#include <string.h>

/* 규칙 = 함수. 클로저가 없으므로 사실은 ctx에서 읽는다.
   각 함수는 별도 심볼이어야 한다 — 규칙 정체성은 (fn, user_data) 쌍. */
static tangine_status is_authenticated(tangine_context *ctx, tangine_spec *const *s, size_t n,
                                  void *ud, bool *act, void **ev) {
    (void)s; (void)n; (void)ud; *ev = NULL;
    *act = ctx->get(ctx, "user") != NULL;
    return TANGINE_OK;
}
static tangine_status is_ip_blocked(tangine_context *ctx, tangine_spec *const *s, size_t n,
                               void *ud, bool *act, void **ev) {
    (void)s; (void)n; (void)ud; *ev = NULL;
    const char *ip = ctx->get(ctx, "ip");
    *act = ip && (strcmp(ip, "6.6.6.6") == 0 || strcmp(ip, "10.6.6.6") == 0);
    return TANGINE_OK;
}
static tangine_status is_internal_ip(tangine_context *ctx, tangine_spec *const *s, size_t n,
                                void *ud, bool *act, void **ev) {
    (void)s; (void)n; (void)ud; *ev = NULL;
    const char *ip = ctx->get(ctx, "ip");
    *act = ip && strncmp(ip, "10.", 3) == 0;
    return TANGINE_OK;
}

int main(void) {
    tangine_graph *g = tangine_graph_create("api:access");
    tangine_rule *auth    = tangine_graph_rule(g, is_authenticated, NULL);
    tangine_rule *blocked = tangine_graph_counter(g, is_ip_blocked, NULL);
    tangine_rule *exempt  = tangine_graph_except(g, is_internal_ip, NULL);
    tangine_rule_attacks(blocked, auth);    /* 차단 IP가 인증을 공격 */
    tangine_rule_attacks(exempt, blocked);  /* 내부 IP가 차단을 무력화 (예외의 예외) */

    tangine_context *ctx = tangine_map_context_create();
    ctx->set(ctx, "user", (void *)"alice");
    ctx->set(ctx, "ip",   (void *)"10.6.6.6");   /* 차단 + 내부 → except가 차단을 게이트 */

    tangine_eval_result *res = NULL;
    if (tangine_graph_evaluate(g, ctx, NULL, &res) == TANGINE_OK) {
        printf("verdict=%+.3f\n", res->verdict);  /* +1.000 → allow */
        tangine_eval_result_destroy(res);       /* results는 graph보다 먼저 해제 */
    }
    tangine_map_context_destroy(ctx);
    tangine_graph_destroy(g);
    return 0;
}
```

요청이 진화해도 매번 2줄 추가일 뿐 구조는 그대로다.
`blocked.attacks(auth)`, `exempt.attacks(blocked)` — 예외의 예외가 간선 하나다.
완전히 해당하는 예외는 차단 규칙의 적용도를 0으로 만들므로 인증 verdict는 `+1`로 돌아온다
(0.1.0까지는 예외가 분모에 들어가 `+1/3`이었다). `examples/quickstart.c` 뒷부분은 등급 규칙과
공격 강도 예시다.

## 등급 규칙, 예외, 공격 강도 (0.2.0)

Go 코어와 같은 의미론이다. 규칙 함수는 예/아니오 대신 **얼마나 해당하는지**를 낼 수 있다.

### verdict 규칙 — `tangine_verdict_func`

```c
typedef tangine_status (*tangine_verdict_func)(tangine_context *ctx, tangine_spec *const *specs, size_t n_specs,
                                     void *user_data, double *out_verdict, void **out_evidence);

tangine_rule *tangine_graph_rule_verdict   (tangine_graph *g, tangine_verdict_func fn, void *user_data);
tangine_rule *tangine_graph_counter_verdict(tangine_graph *g, tangine_verdict_func fn, void *user_data);
tangine_rule *tangine_graph_except_verdict (tangine_graph *g, tangine_verdict_func fn, void *user_data);
```

| `*out_verdict` | 의미 |
|---|---|
| `+1` | 완전히 해당 (bool 규칙의 `true`) |
| `0` | **반쯤 해당** |
| `-1` | 해당 없음 (bool 규칙의 `false`) |

**해당 없음은 0이 아니라 −1이다. 0은 '반쯤 해당'이다.** bool 습관대로 "아니오"를
`*out_verdict = 0.0`으로 쓰면 규칙이 꺼지지 않는다. 적용도 0.5로 `activated`인 채 남고, 들어오는
간선도 평가되고, 결론이면 verdict가 -1이 아니라 0에서 출발하고, 배제자면 대상을 배제한다.
(받는 지지가 없으면 지지·반박·예외로 내보내는 신호는 0과 -1이 똑같이 0이다.) **엔진은 이 실수를 검출하지 못한다 —
0은 합법적인 값이므로 사용자가 알아서 조심해야 한다.** 해당하지 않으면 `-1.0`을 낸다.

- `v`는 `[-1, +1]` 안이어야 한다. NaN이나 범위 밖 값(±inf 포함)이면 평가가 멈추고
  `TANGINE_ERR_RULE`을 반환하며, `tangine_graph_last_error`는
  `rule "<id>": rule verdict <v> out of range [-1, 1]`이다(규칙 함수가 실패를 반환한 경우와
  같은 코드). 그 규칙이 낸 evidence는 dtor가 등록돼 있으면 회수된다.
- `v == -1`이고 강도가 0보다 큰 지지 간선이 없으면 공격자 평가를 건너뛴다. 유효한 지지(`S > 0`)는 비활성 규칙도 활성화한다.
- `tangine_trace_entry.rule_verdict`에 규칙 자신의 `v`가 남는다(실행되지 않은 노드는 `-1`).
  `activated`는 `rule_verdict > -1`이거나 유효한 지지 `S > 0`이 들어왔다는 뜻이다.
- `tangine_eval_result.applicability`는 warrant의 `a_eff`(아래)다.
- verdict 규칙과 bool 규칙은 한 그래프에 섞어 쓸 수 있다. 정체성 키는 여전히 `(fn, user_data)`다.

### bool 규칙 호환 — `tangine_rule_func`

기존 `tangine_graph_rule/counter/except`와 `tangine_rule_func`(`bool *out_activated`)는 그대로다.
`true` → `+1`, `false` → `-1`로 바뀌며, 같은 그래프를 ±1을 내는 verdict 규칙으로 만든 것과
판정값이 비트 단위로 같다.

### 지지, 반박(Counter), 예외(Except)

- **반박**(`tangine_graph_counter*`, 그리고 예외가 아닌 모든 공격자)은 결론에 맞서는 주장이다.
  양의 판정값만 반박 강도 `A`에 기여한다.
- **지지**는 `tangine_rule_supports(source, target)` 또는 `tangine_rule_supports_with_force(source, target, force)`로 연결한다. 양의 판정값만 지지 강도 `S`에 기여한다. 같은 방향의 두 간선은 종류가 달라도 중복이다.
- **예외**(`tangine_graph_except*`, `TANGINE_DEFEATER`)는 "이 경우엔 규칙이 적용되지 않는다"는 말이다.
  분모에 더하지 않고 대상의 적용도를 곱셈으로 깎는다. 완전히 해당하는 예외 하나면 대상은
  `-1`이 된다. 판정이 0.5인 예외 셋이면 적용도가 `(1 − 0.5)³ = 0.125`만 남는다.
  (0.1.0에서는 예외 셋이 붙어도 `-0.5`까지만 내려갔다.)
- `TANGINE_STRICT` 노드는 지지와 반박, 예외를 모두 무시한다.

### 공격 강도 — `tangine_rule_attacks_with_force`

```c
tangine_rule_attacks(blocked, auth);                     /* F = 1 (기존 동작 그대로) */
tangine_rule_attacks_with_force(hint, auth, 0.3);        /* 약한 반박 */
tangine_rule_attacks_with_force(partial, rule, 0.5);     /* 적용도를 최대 절반만 깎는 예외 */
```

`F ∈ [0, 1]`은 지지와 반박 항, 예외 게이트에 곱해진다(지지는 `tangine_rule_supports_with_force`). NaN이거나 범위 밖이면 간선을 추가하지
않고 `TANGINE_ERR_INVALID_ARG`를 반환하며, **빌더 오류도 래치**해 이후 `tangine_graph_evaluate` /
`tangine_graph_run`이 `TANGINE_ERR_BUILDER`로 실패한다(Qualifier와 같은 관례).
반환값을 무시해도 간선이 빠진 그래프가 조용히 평가되지 않게 하기 위함이다.
NULL 인자나 다른 graph의 규칙도 `TANGINE_ERR_INVALID_ARG`를 반환하고 래치한다(둘 다 NULL이면 래치할 graph가 없어 반환만 한다).
`tangine_rule_attacks`, `tangine_rule_supports*`, `tangine_rule_supersedes`도 같다.

### Qualifier

`tangine_rule_qualifier`는 NaN도 거부한다(지연 빌더 오류, `TANGINE_ERR_BUILDER`).

## 배제 — `tangine_rule_supersedes` (0.3.0)

```c
tangine_rule_supersedes(vip, general);   /* vip의 a_eff > 0이면 general을 집계에서 배제 */
```

`Attacks`와 달리 평형식에 들어가지 않는 크리스프 우선권이다. 배제자의 적용도
`a_eff`가 0보다 크면 대상의 `tangine_trace_entry.excluded`가
`true`가 된다(보고 전용, 대상 verdict는 그대로). 지지와 예외 게이트는 반영하고 반박은 반영하지 않으며,
`TANGINE_STRICT` 배제자는 `a_eff = (v+1)/2`다. a_eff가 일부만 남아도 전부 배제한다.

- VIP 할인이 일반 할인을 배제할 때 "정지된 VIP" 예외가 VIP 할인을 완전히 막으면(a_eff 0)
  일반 할인은 배제되지 않는다. 예외 force가 0.5면(a_eff 0.5) 배제된다. 반박은 배제를 풀지 않는다.
- 배제된 노드도 자기 배제권을 유지한다(x ⊐ y ⊐ z에서 y가 배제돼도 z는 배제된다).
- supersede 간선 순환은 `TANGINE_ERR_CYCLE`(`supersede cycle detected at …`).
- Run trace와 Evaluate trace(`opt.trace`, 결론별) 모두 `excluded`를 채운다.

### ABI 변경 (0.2.0 → 0.3.0)

- `tangine_trace_entry` 끝에 `excluded`가 추가되어 구조체 크기가 바뀌었다. 0.2.0으로 빌드한 객체
  파일과 섞지 말고 다시 컴파일한다. 새 심볼 `tangine_rule_supersedes`만 추가됐다.

### ABI 변경 (0.1.0 → 0.2.0)

- `tangine_eval_result` 끝에 `applicability`, `tangine_trace_entry` 끝에 `rule_verdict`가 추가되어
  **두 구조체의 크기가 바뀌었다.** 기존 필드의 오프셋은 그대로라 소스 호환이지만,
  `tangine_results_items` / `tangine_trace_all`이 돌려주는 배열을 인덱싱하므로 **0.1.0으로 빌드한
  객체 파일과 섞지 말고 다시 컴파일**한다. 지정 초기화(`.name = …`)로 만든 코드는 수정이 필요 없다.
- 기존 함수 시그니처(`tangine_rule_func`, `tangine_graph_rule/counter/except`, `tangine_rule_attacks`,
  `tangine_rule_qualifier`)는 바뀌지 않았다. 새 심볼만 추가됐다.

## C 규약

다른 포트에는 없는, C 포트를 안전하게 쓰기 위한 규약이다.

### 에러 처리 — 예외 대신 상태 코드 + 지연 보고

- 대부분의 함수는 `tangine_status`를 반환한다 (`TANGINE_OK`, `TANGINE_ERR_CYCLE`, `TANGINE_ERR_RUN_CYCLE`,
  `TANGINE_ERR_RUN_DEPTH`, `TANGINE_ERR_INVALID_ARG` 등).
- 등록 함수(`tangine_graph_rule/counter/except`, `..._verdict`)는 실패 시 `NULL`을 반환한다.
- 간선 함수(`tangine_rule_attacks*`, `tangine_rule_supports*`, `tangine_rule_supersedes`)는 인자 검증 실패 시 상태 코드를 반환하고 빌더 오류도 래치한다.
- 빌더 체인(`tangine_rule_with`, `tangine_rule_qualifier`, `tangine_rule_run_on`, `tangine_rule_run`)은
  체이닝을 위해 `self`를 반환하고, **오류를 래치(지연 기록)** 한다 — 실제 보고는
  `tangine_graph_evaluate` / `tangine_graph_run` 진입 시 `TANGINE_ERR_BUILDER`로 이뤄진다.
- 마지막 오류 메시지는 `tangine_graph_last_error(g)`로 조회한다 (graph 소유 버퍼, 다음 오류가 덮어씀).

### 메모리 소유권 (반드시 이 표를 따른다)

| 객체 | 생성 | 소유자 | 해제 |
|---|---|---|---|
| `tangine_graph` | `tangine_graph_create` | 호출자 | `tangine_graph_destroy` — 내부 rule 메타·핸들·ID 문자열·간선 일괄 해제 |
| `tangine_rule` 핸들 | `tangine_graph_rule` 등 | **graph** | `tangine_graph_destroy`가 함께 해제. 호출자는 절대 free 금지 |
| `tangine_spec` | 호출자 | **호출자** | graph는 포인터만 차용. **graph보다 오래 살아야 한다** |
| `tangine_context` | 호출자 | 호출자 | `tangine_map_context_destroy` (또는 사용자 구현의 소멸 함수) |
| evidence (`void *`) | 규칙 함수 | 기본: 규칙 작성자 (엔진은 free 안 함) / dtor 등록 시: 결과 객체 | dtor 등록 시 결과 해제가 evidence마다 정확히 1회 호출 |
| `tangine_eval_result` | `tangine_graph_evaluate` | 호출자 | `tangine_eval_result_destroy` |
| `tangine_run_result` | `tangine_graph_run` | 호출자 | `tangine_run_result_destroy` — results + trace + evidence 풀 일괄 해제 |
| 결과/trace 내 `const char *name` | graph | **graph** | 결과는 문자열을 차용 → **results/trace는 graph보다 먼저 해제** |

> **핵심 규칙: `tangine_eval_result` / `tangine_run_result`는 그것을 만든 `tangine_graph`보다 먼저 해제한다.**
> 결과 객체가 graph 소유 문자열을 차용하기 때문이다.

### 클로저 대체 — `fn + void *user_data`

C에는 클로저가 없다. 모든 콜백은 **함수 포인터 + `void *user_data`** 쌍이다.
규칙의 정체성 키도 `(fn, user_data)` 쌍이다:

- 같은 `fn`을 서로 다른 `user_data`로 등록 → **서로 다른 규칙** (다른 ID).
- 기준과 한정사까지 적용한 최종 ID가 같으면 평가 전에 중복 오류를 반환한다.

같은 함수를 다른 기준으로 재사용하려면 `user_data` 또는 `tangine_rule_with(spec)`로 구분한다
(클로저 팩토리 불필요).

### evidence 소유권

규칙 함수의 `out_evidence`는 기본적으로 **차용(`void *`)** 이다 — 엔진은 절대 free하지 않는다.
소유를 결과 객체로 넘기려면 `tangine_graph_set_evidence_destructor(g, dtor)`를 등록한다. 그러면
결과 해제 시 평가 패스에서 생산된 **서로 다른 evidence 포인터마다 정확히 1회** dtor가 호출된다
(evidence는 result와 trace 양쪽에 같은 포인터로 나타날 수 있으므로 "등장 횟수"가 아니라
노드당 1개 기준).

### 스레드

단일 스레드 가정. graph 구성·평가·해제를 동시 스레드에서 섞지 않는다 (Go 코어도 동일).

## Run / RunOn — 판단 후 행동

`tangine_graph_evaluate`는 판단만 하고 반환한다(순수·멱등). `tangine_graph_run`은 먼저 full pass로
판단한 뒤, **Active** 노드마다 핸들러를 발화한다. 노드는 `activated && verdict > 0`일 때만
Active다 — 그것이 유일한 이벤트다. `activated`는 `v > -1` 또는 유효한 지지 강도 `S > 0`을 뜻한다.

```c
static tangine_status audit(const tangine_trace_entry *self, const tangine_trace *t, void *ud) {
    (void)t; (void)ud;
    printf("fired: %s (verdict=%+.3f)\n", self->name, self->verdict);
    return TANGINE_OK;   /* TANGINE_OK 외 반환 시 Run이 TANGINE_ERR_HANDLER로 중단 */
}

tangine_rule *r = tangine_graph_rule(g, is_authenticated, NULL);
tangine_rule_run_on(r, audit, NULL);                 /* Active 발화 핸들러 */
tangine_rule_run(r, notify_subgraph);                /* Active → 하위 그래프 Run (실행 합성) */

tangine_run_result *rr = NULL;
if (tangine_graph_run(g, ctx, NULL, &rr) == TANGINE_OK) {
    const tangine_trace *tr = tangine_run_result_trace(rr);
    size_t n; const tangine_trace_entry *all = tangine_trace_all(tr, &n);   /* 전 노드, 등록 순서 */
    /* tangine_trace_get(tr, name), tangine_trace_ctx(tr)로도 조회 */
}
if (rr) tangine_run_result_destroy(rr);              /* NULL이 아니면 항상 해제 */
```

- 핸들러는 등록 순서로 발화하며 첫 오류에서 Run이 중단된다.
- 각 `tangine_trace_entry`는 **Claim**(`name`) · **Ground**(`ground` = ctx 그대로) ·
  **Backing**(`specs`) · **Verdict**와 규칙 자신의 `rule_verdict`를 노출한다 — 별도 뷰 없이
  감사/설명이 가능하다.
- 실행 합성: `tangine_rule_run(r, sub)`은 Active 노드에서 하위 그래프 `sub`를 같은 ctx로 Run한다.
  판단은 `attacks`로 위로, 실행은 `run`으로 아래로 합성된다. 하위 그래프 verdict는 격리(즉시
  폐기)되고 **오류만** 전파된다. 실행 합성은 DAG여야 하며 순환은 `TANGINE_ERR_RUN_CYCLE`,
  깊이는 64로 제한(`TANGINE_ERR_RUN_DEPTH`)된다. `sub`는 차용 — 부모 graph destroy가 해제하지 않는다.

## 테스트 헬퍼 — 테이블 주도 케이스

```c
tangine_test_case cases[] = {
    { .name = "authed normal",   .ctx = authed,   .opt = NULL, .expect = tangine_verdict_above(0.0)    },
    { .name = "blocked ip",      .ctx = blocked,  .opt = NULL, .expect = tangine_verdict_at_most(0.0)  },
    { .name = "internal rescue", .ctx = internal, .opt = NULL, .expect = tangine_verdict_above(0.5)    },
    { .name = "anonymous",       .ctx = NULL,     .opt = NULL, .expect = tangine_verdict_at_most(-1.0) },
};
char why[256];
tangine_status st = tangine_run_cases(g, cases, 4, why, sizeof why);   /* 첫 실패에서 중단, why에 "[케이스명] 사유" */
```

- `.ctx = NULL`이면 케이스마다 임시 `tangine_map_context`를 만들고 해제한다.
- 단건 대조는 `tangine_expect_check(results, expectation, errbuf, errlen)`.

| 기대값 | 조건 |
|---|---|
| `tangine_verdict_above(v)` | verdict > v |
| `tangine_verdict_at_most(v)` | verdict ≤ v |
| `tangine_verdict_between(lo, hi)` | lo < verdict ≤ hi |
| `tangine_no_result()` | 결과 0건(`results`가 NULL) |

`tangine_run_cases`는 `tangine_graph_evaluate`로 판정하므로 비활성 결론도 결과 한 건(verdict −1)이다.
거기에 `tangine_no_result()`를 쓰면 실패한다.

## 4개 포트 API 대응표

| Go | TypeScript | Python | C |
|---|---|---|---|
| `tangine.NewGraph("name")` | `new Graph("name")` | `Graph("name")` | `tangine_graph_create("name")` |
| `g.Rule(fn)` | `g.rule(fn)` | `g.rule(fn)` | `tangine_graph_rule(g, fn, ud)` |
| `g.Counter(fn)` | `g.counter(fn)` | `g.counter(fn)` | `tangine_graph_counter(g, fn, ud)` |
| `g.Except(fn)` | `g.except(fn)` | `g.except_(fn)` | `tangine_graph_except(g, fn, ud)` |
| `g.Rule(fn)` (`(float64, any)` 반환) | `g.rule(fn)` (`[number, unknown]` 반환) | `g.rule(fn)` (`(float, Any)` 반환) | `tangine_graph_rule_verdict(g, fn, ud)` (`counter`/`except`도 같다) |
| `r.Attacks(t)` | `r.attacks(t)` | `r.attacks(t)` | `tangine_rule_attacks(r, t)` |
| `r.Attacks(t, f)` | `r.attacks(t, f)` | `r.attacks(t, force=f)` | `tangine_rule_attacks_with_force(r, t, f)` |
| `r.Supports(t)` | `r.supports(t)` | `r.supports(t)` | `tangine_rule_supports(r, t)` |
| `r.Supports(t, f)` | `r.supports(t, f)` | `r.supports(t, force=f)` | `tangine_rule_supports_with_force(r, t, f)` |
| `r.Supersedes(t)` | `r.supersedes(t)` | `r.supersedes(t)` | `tangine_rule_supersedes(r, t)` |
| `EvalResult.Applicability` | `EvalResult.applicability` | `EvalResult.applicability` | `tangine_eval_result.applicability` |
| `TraceEntry.RuleVerdict` | `TraceEntry.ruleVerdict` | `TraceEntry.rule_verdict` | `tangine_trace_entry.rule_verdict` |
| `r.With(spec)` | `r.with(spec)` | `r.with_spec(spec)` | `tangine_rule_with(r, spec)` |
| `r.Qualifier(q)` | `r.qualifier(q)` | `r.qualifier(q)` | `tangine_rule_qualifier(r, q)` |
| `r.RunOn(h)` | `r.runOn(h)` | `r.run_on(h)` | `tangine_rule_run_on(r, h, ud)` |
| `r.Run(sub)` | `r.run(sub)` | `r.run(sub)` | `tangine_rule_run(r, sub)` |
| `g.Evaluate(ctx, opt)` | `g.evaluate(ctx, opt)` | `g.evaluate(ctx, opt)` | `tangine_graph_evaluate(g, ctx, opt, &res)` |
| `g.Run(ctx, opt)` | `g.run(ctx, opt)` | `g.run(ctx, opt)` | `tangine_graph_run(g, ctx, opt, &rr)` |
| `tangine.NewContext()` | `newContext()` | `MapContext()` | `tangine_map_context_create()` |
| `tangine.VerdictAbove(v)` | `verdictAbove(v)` | `verdict_above(v)` | `tangine_verdict_above(v)` |
| `tangine.NoResult` | `noResult` | `no_result` | `tangine_no_result()` |
| `tangine.RunCases(t, g, cs)` | `TestCase` 타입만 (러너 없음) | `TestCase` 타입만 (러너 없음) | `tangine_run_cases(g, cs, n, buf, len)` |
| (GC) | (GC) | (GC) | `tangine_*_destroy` 쌍 (호출자 책임) |

> **포트 차이**: 테이블 주도 러너는 Go의 `tangine.RunCases`와 C의 `tangine_run_cases`에만 있다.
> TS/Py는 `TestCase` 타입과 `verdictAbove`/`verdict_above` 등 기대값 헬퍼만 노출하고, 케이스를
> 도는 루프는 사용자가 직접 작성한다.

## 4개 포트 동작 일치 검증표

| 시나리오 | Go | TS | Python | C |
|---|---|---|---|---|
| 단일 warrant | 1.0 | 1.0 | 1.0 | 1.0 |
| warrant + counter | 0.0 | 0.0 | 0.0 | 0.0 |
| 보상 체인 (W←R←D, 예외 게이트) | 1.0 | 1.0 | 1.0 | 1.0 |
| 보상 체인, 예외 강도 0.5 | 1 | 1 | 1 | 1 |
| qualifier 0.0 | -1.0 | -1.0 | -1.0 | -1.0 |
| 비활성 규칙 | −1 | −1 | −1 | −1 |
| 기본 모드의 defeats 순환 | error | throw | raise | `TANGINE_ERR_CYCLE` |
| run 순환 / 깊이 초과 | error | throw | raise | `TANGINE_ERR_RUN_CYCLE` / `TANGINE_ERR_RUN_DEPTH` |
| Run: Active만 발화, 핸들러→하위그래프, verdict 격리 | 동일 | 동일 | 동일 | 동일 |

예외 게이트·verdict 규칙·force 의미론은 네 포트 모두에 들어갔다. 옛 의미론(예외가 분모)에서는 보상 체인이 1/3이었다.

## 공개 API 표면

전 심볼은 `include/tangine/tangine.h` 하나에 선언된다.

| 분류 | 심볼 |
|---|---|
| 상태/에러 | `tangine_status`, `tangine_graph_last_error` |
| Context | `tangine_context`(vtable), `tangine_map_context_create/destroy` |
| Spec | `tangine_spec`(vtable), `tangine_find_spec` |
| 타입 | `tangine_strength`, `tangine_eval_method`, `tangine_eval_option`, `tangine_trace_entry`, `tangine_eval_result` |
| Graph | `tangine_graph_create/destroy`, `tangine_graph_rule/counter/except`, `tangine_graph_rule/counter/except_verdict`, `tangine_graph_set_evidence_destructor` |
| 규칙 함수 | `tangine_rule_func`(bool), `tangine_verdict_func`(verdict) |
| Rule 빌더 | `tangine_rule_attacks`, `tangine_rule_attacks_with_force`, `tangine_rule_supports`, `tangine_rule_supports_with_force`, `tangine_rule_supersedes`, `tangine_rule_all`, `tangine_rule_any`, `tangine_rule_with`, `tangine_rule_qualifier`, `tangine_rule_run_on`, `tangine_rule_run`, `tangine_rule_id` |
| 평가 | `tangine_graph_evaluate`, `tangine_graph_evaluate_trace`, `tangine_eval_result_destroy` |
| Run | `tangine_graph_run`, `tangine_run_result_results/trace/destroy`, `tangine_trace_all/get/ctx`, `tangine_node_handler` |
| 테스트 | `tangine_expectation`, `tangine_verdict_above/at_most/between`, `tangine_no_result`, `tangine_expect_check`, `tangine_test_case`, `tangine_run_cases` |
| 함수 계약 (tangstd용) | 오류 `tangine_error`, `tangine_errorf/error_wrap/error_message/error_as/error_is/error_free`; 값(Go `any`) `tangine_value`, `tangine_value_*`; `tangine_map_context_set_value_destructor`; Spec `tangine_in_spec_value/in_spec_path/out_spec/new_string_list_spec`, `tangine_string_list_spec_items`, `tangine_in_spec_name/out_spec_name`, `tangine_spec_validate_error`, `tangine_spec_free`; 입출력 `tangine_arg/opt_arg/specs_get/specs_set`, `tangine_fact`; do `tangine_do_func`; 등록 `TANGINE_WILDCARD_NAME`, `tangine_func_kind`, `tangine_func_entry`, `tangine_registry`, `tangine_kind_of`, `tangine_registry_find/validate/check`; Usage `tangine_param`, `tangine_usage`, `tangine_parse_usage`, `tangine_usage_free` |

함수 계약 API는 Go `InSpec`/`OutSpec`/`CtxRef`/`Arg`/`OptArg`/`Specs.Get`·`Set`/`Fact`/`Registry`/`FuncEntry`/`ParseUsage`/`StringListSpec`의 C판이다. Go와 다른 점: 경로는 맵만 따라간다(구조체 필드 없음), Usage YAML은 블록·한 줄 흐름 꼴만 읽는다, `Registry.Check`는 C 함수 이름이 `<접두사>_<snake(등록 이름)>`인지로 맞추고 Go의 함수 이름(FuncName) 검사는 없다, `GoContext`·memo는 옮기지 않았다.

## 이름

이 프로젝트는 철학자 스티븐 툴민(Stephen Toulmin, 1922–2009)의 논증 모델을 구현한다. 툴민 본인, 유족, 관련 기관과 관계가 없고 그들의 승인이나 후원을 받지 않은 독립 프로젝트다.

## License

MIT — [`LICENSE`](LICENSE)와 [`NOTICE`](NOTICE) 참조.


## 목록 판정

`tangine_rule_all(rule, "xs", "x")`와 `tangine_rule_any(rule, "xs", "x")`는 맥락의 `tangine_value` 목록 xs를 순서대로 끝까지 판정한다. 각 원소를 독립 자식 맥락의 x에 바인딩하며 부모 키는 읽기만 한다. 자식 맥락이 차용하는 값의 수명은 호출자가 관리한다. All은 최솟값(빈 목록 +1), Any는 최댓값(빈 목록 −1)을 반환한다. 목록이 없거나 형이 다르면 오류다. 한 규칙에 한정사를 두 번 지정할 수 없다.

한정사 근거는 상위 결과가 소유하는 `const tangine_results *`다. `tangine_results_items`로 원소별 이름, 판정값, 적용도와 근거를 읽는다. 그래프에 등록한 근거 소멸자는 원소별 사용자 근거에 적용된다. 예시는 `tests/test_quantify.c`에 있다.

## 판정 기록

이름이 있는 그래프의 `tangine_graph_evaluate`가 성공하면 `ctx["judgments"][그래프 이름]`에 결과를 기록한다. `verdict`는 유일한 일반 결론의 판정값이다. 비활성 결론은 −1이다. `results`에는 순서대로 이름, 판정값, 적용도, 근거와 요청한 경우 추적 정보가 담긴다. 근거 소멸자가 `tangine_value_release`이면 값의 참조를 보존한다. 수명이 불분명한 원시 포인터는 nil로 기록한다. 한정사 근거는 원소별 결과 목록이다.

`judgments`는 맥락이 소유하는 읽기 전용 예약 키다. 사용자 구현 맥락은 이 키에 전달받은 맵을 교체하거나 맥락을 파기할 때 `tangine_value_release`로 해제해야 한다. 같은 이름으로 다시 평가하면 해당 기록만 교체한다. 실패한 평가는 기존 기록을 교체하지 않는다. `tangine_graph_run`은 별도 실행 경로이며 이 기록을 쓰지 않는다.
