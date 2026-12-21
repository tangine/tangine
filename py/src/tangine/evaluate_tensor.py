from __future__ import annotations
from typing import Any


def evaluate_tensor(
    v: Any, q: Any, f_counter: Any, f_except: Any, *, by_level: bool = False,
) -> tuple[Any, Any]:
    """위상 순서로 놓인 노드 N개의 판정을 torch 텐서로 한꺼번에 계산한다(미분 가능).

    Graph.evaluate와 같은 식이다. 공격자의 값은 그 공격자의 최종 판정이다(재귀와 같은 값, 근사 없음).

        a[i]       = (v[i] + 1) / 2
        S[i]       = Σ_j f_counter[i, j] · max(0, verdict[j])
        G[i]       = Π_j (1 − f_except[i, j] · max(0, verdict[j]))
        verdict[i] = 2 · q[i] · a[i] · G[i] / (1 + S[i]) − 1

    - v: [..., N] 규칙 자신의 판정 ∈ [-1, 1]. -1(해당 없음)이면 a = 0이라 판정 -1, 공격자로서 기여 0.
    - q: [N] 또는 [..., N] qualifier ∈ [0, 1].
    - f_counter, f_except: [..., N, N]. [i, j]는 공격자 j가 대상 i를 반박(분모)·예외(게이트)로 공격하는
      세기 F ∈ [0, 1]. 노드는 위상 순서여야 한다: j < i인 아래 삼각만 쓰고, j ≥ i 칸이 0이 아니면 ValueError.
      역할은 간선마다 준다. Graph로 옮길 때는 공격자 j가 except면 f_except에, 아니면 f_counter에 넣는다.
      같은 쌍의 같은 역할 간선은 하나다(반박 여럿은 세기를 더해도 같지만 F ≤ 1을 넘을 수 있다).
    - 앞쪽 배치 차원은 서로 브로드캐스트된다.
    - by_level: True면 서로 의존하지 않는 노드(같은 수준)를 한 걸음에 계산한다. 값은 같다.

    반환: (verdict [..., N], applicability [..., N]). applicability = a · G(EvalResult.applicability의 a_eff).
    모든 노드의 값을 돌려준다(Graph.evaluate는 적용된 warrant만 돌려준다).

    예외의 곱은 로그 공간이 아니라 직접 곱이다. 1 − x를 잘라 로그를 쓰면 완전 기각(F · a = 1)의
    판정이 정확히 -1이 되지 않는다. strict·supersedes·trace·run은 이 함수의 범위 밖이다.
    torch는 이 함수를 부를 때만 불러온다(`pip install tangine[torch]`).
    """
    import torch

    v = torch.as_tensor(v)
    if not torch.is_floating_point(v):
        v = v.to(torch.get_default_dtype())
    q = torch.as_tensor(q, dtype=v.dtype, device=v.device)
    fc = torch.as_tensor(f_counter, dtype=v.dtype, device=v.device)
    fx = torch.as_tensor(f_except, dtype=v.dtype, device=v.device)
    n = v.shape[-1]
    if q.shape[-1:] != (n,) or fc.shape[-2:] != (n, n) or fx.shape[-2:] != (n, n):
        raise ValueError(
            "tangine: shapes must be v [..., N], q [..., N], f_counter and f_except [..., N, N]"
        )
    for t, lo, hi, what in (
        (v, -1.0, 1.0, "rule verdict must be between -1.0 and 1.0"),
        (q, 0.0, 1.0, "qualifier must be between 0.0 and 1.0"),
        (fc, 0.0, 1.0, "force must be between 0.0 and 1.0"),
        (fx, 0.0, 1.0, "force must be between 0.0 and 1.0"),
    ):
        d = t.detach()
        if bool(torch.isnan(d).any() or (d < lo).any() or (d > hi).any()):
            raise ValueError(f"tangine: {what}")
    upper = torch.ones(n, n, dtype=torch.bool, device=v.device).triu()
    if bool((fc.detach()[..., upper] != 0).any() or (fx.detach()[..., upper] != 0).any()):
        raise ValueError(
            "tangine: attack forces must be strictly lower triangular "
            "(attacker j < target i, nodes in topological order)"
        )

    batch = torch.broadcast_shapes(v.shape[:-1], q.shape[:-1], fc.shape[:-2], fx.shape[:-2])
    a = ((v + 1.0) / 2.0).expand(*batch, n)
    q = q.expand(*batch, n)
    fc = fc.expand(*batch, n, n)
    fx = fx.expand(*batch, n, n)

    if by_level:
        # 수준 = 1 + 공격자들의 최대 수준. 같은 수준의 노드끼리는 간선이 없다
        nz = ((fc.detach() != 0) | (fx.detach() != 0)).reshape(-1, n, n).any(0).tolist()
        level: list[int] = []
        for i in range(n):
            level.append(1 + max((level[j] for j in range(i) if nz[i][j]), default=-1))
        groups = [
            [i for i in range(n) if level[i] == lv] for lv in range(max(level, default=-1) + 1)
        ]
    else:
        groups = [[i] for i in range(n)]

    # 아직 계산하지 않은 노드의 최종 적용도는 0이다. 그 노드에서 오는 세기는 0이라 값에 들지 않는다
    final = torch.zeros_like(a)
    gate = torch.ones_like(a)
    for idx in groups:
        ix = torch.tensor(idx, device=v.device)
        att = (2 * final - 1).relu().unsqueeze(-2)                                   # [..., 1, N]
        s = (fc.index_select(-2, ix) * att).sum(-1)                 # 반박: 분모 항
        g = torch.prod(1.0 - fx.index_select(-2, ix) * att, dim=-1)  # 예외: 적용도 게이트
        raw = q.index_select(-1, ix) * a.index_select(-1, ix) * g / (1.0 + s)
        final = final.index_copy(-1, ix, raw)
        gate = gate.index_copy(-1, ix, g)
    return 2.0 * final - 1.0, a * gate
