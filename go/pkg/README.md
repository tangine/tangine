# pkg/

## 핵심 엔진

| 패키지 | 설명 | 주요 API |
|---|---|---|
| `tangine` | 반박 그래프와 분할 정규화 판정을 제공하는 핵심 엔진 | `NewGraph`, `Evaluate`, `Run`, `Tick`, `RunCases` |

## 표준 함수 패키지 (tangstd)

판정 패키지(`policy`, `state`, `approve`, `price`, `feature`, `moderate`, `expression`)와 런타임 패키지(`auth`, `authz`, `cache`, `client`, `config`, `crypto`, `errors`, `file`, `image`, `mail`, `pagination`, `pgtypex`, `queue`, `redact`, `response`, `session`, `storage`, `text`)는 별도 저장소로 옮겼다. `tangstd/<패키지>`는 TANGDOWN 문서에서 쓰는 논리 경로이고, Go import 경로는 `github.com/tangine/<모듈>/go/pkg/<패키지>`다. 예를 들어 `tangstd/policy`는 `github.com/tangine/tangbiz/go/pkg/policy`다. rule·do 함수 규격과 패키지별 모듈 표는 [tangstd](https://github.com/tangine/tangstd) `README.md`에 있다.
