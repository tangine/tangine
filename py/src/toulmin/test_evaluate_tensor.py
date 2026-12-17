import importlib.util
import random
import subprocess
import sys

import pytest

from toulmin import Graph, MapContext
from toulmin.evaluate_tensor import evaluate_tensor

needs_torch = pytest.mark.skipif(
    importlib.util.find_spec("torch") is None, reason="torch not installed"
)


def engine(nodes, edges):
    """nodes = [(role, v, q)], edges = [(공격자 j, 대상 i, F)] → 노드마다 Graph의 판정, warrant의 a_eff."""
    g = Graph("tensor")
    fns, rules = [], []
    for role, v, q in nodes:
        fn = (lambda ctx, specs, v=v: (v, None))
        fns.append(fn)
        reg = {"rule": g.rule, "counter": g.counter, "except": g.except_}[role]
        rules.append(reg(fn).qualifier(q))
    for j, i, f in edges:
        rules[j].attacks(rules[i], f)
    sinks = set(range(len(nodes))) - {j for j, _, _ in edges}
    if len(sinks) != 1 or nodes[next(iter(sinks))][0] != "rule":
        root = g.rule(lambda ctx, specs: (1., None))
        for i in sinks:
            rules[i].attacks(root)
    run = g.run(MapContext())
    entries = run.trace.all()[:len(nodes)]
    verdicts = [e.verdict if e.activated else -1.0 for e in entries]
    names = [e.name for e in entries]
    applicability = {names.index(r.name): r.applicability for r in run.results if r.name in names}
    return verdicts, applicability


def tensors(nodes, edges, dtype=None):
    import torch
    dtype = dtype or torch.float64
    n = len(nodes)
    v = torch.tensor([x[1] for x in nodes], dtype=dtype)
    q = torch.tensor([x[2] for x in nodes], dtype=dtype)
    fc = torch.zeros(n, n, dtype=dtype)
    fx = torch.zeros(n, n, dtype=dtype)
    for j, i, f in edges:
        (fx if nodes[j][0] == "except" else fc)[i, j] = f
    return v, q, fc, fx


def random_dag(rng, n):
    nodes = []
    for _ in range(n):
        role = rng.choice(["rule", "counter", "except"])
        v = rng.choice([1.0, -1.0, 0.0, rng.uniform(-1, 1), rng.uniform(-1, 1)])
        q = rng.choice([1.0, rng.uniform(0.3, 1)])
        nodes.append((role, v, q))
    edges = [(j, i, rng.choice([1.0, rng.uniform(0, 1), rng.uniform(0, 1)]))
             for i in range(n) for j in range(i) if rng.random() < 0.4]
    return nodes, edges


@needs_torch
@pytest.mark.parametrize("seed", range(40))
def test_random_dags_match_graph(seed):
    rng = random.Random(seed)
    nodes, edges = random_dag(rng, rng.randint(2, 14))
    want, app = engine(nodes, edges)
    for by_level in (False, True):
        verdict, applicability = evaluate_tensor(*tensors(nodes, edges), by_level=by_level)
        assert max(abs(a - b) for a, b in zip(verdict.tolist(), want)) < 1e-12
        for k, a_eff in app.items():
            assert abs(applicability[k].item() - a_eff) < 1e-12


@needs_torch
def test_reinstatement_chain():
    # 예외 사슬 x0 → x1 → … → claim: 깊이에 따라 판정이 번갈아 뒤집힌다(재확립)
    for depth in range(1, 6):
        nodes = [("except", 1.0, 1.0)] * depth + [("rule", 1.0, 1.0)]
        edges = [(k, k + 1, 1.0) for k in range(depth)]
        verdict, _ = evaluate_tensor(*tensors(nodes, edges))
        assert verdict[-1].item() == (1.0 if depth % 2 == 0 else -1.0)
        assert verdict.tolist() == engine(nodes, edges)[0]
    # 세기가 1이 아닌 깊이 4 사슬과 반박
    nodes = [("except", 0.8, 1.0), ("except", 0.5, 0.95), ("except", 0.6, 1.0),
             ("except", 0.9, 0.9), ("counter", 0.4, 0.8), ("rule", 0.6, 0.9)]
    edges = [(0, 1, 0.6), (1, 2, 0.9), (2, 3, 0.7), (3, 5, 0.8), (4, 5, 0.5)]
    verdict, _ = evaluate_tensor(*tensors(nodes, edges))
    assert verdict.tolist() == pytest.approx(engine(nodes, edges)[0], abs=1e-12)


@needs_torch
def test_inactive_node():
    nodes = [("except", -1.0, 1.0), ("counter", -1.0, 1.0), ("rule", 0.5, 1.0)]
    verdict, applicability = evaluate_tensor(*tensors(nodes, [(0, 2, 1.0), (1, 2, 1.0)]))
    assert verdict.tolist() == [-1.0, -1.0, 0.5]
    assert applicability.tolist() == [0.0, 0.0, 0.75]


@needs_torch
@pytest.mark.parametrize("f,counter,except_", [
    (0.0, 1.0, 1.0), (0.25, 0.6, 0.5), (0.5, 0.333, 0.0), (0.75, 0.143, -0.5), (1.0, 0.0, -1.0),
])
def test_boundary_table(f, counter, except_):
    for role, want in (("counter", counter), ("except", except_)):
        nodes = [(role, 1.0, 1.0), ("rule", 1.0, 1.0)]
        verdict, _ = evaluate_tensor(*tensors(nodes, [(0, 1, f)]))
        assert verdict[1].item() == pytest.approx(want, abs=1e-3)
    nodes = [("except", 1.0, 1.0), ("rule", 1.0, 1.0)]
    assert evaluate_tensor(*tensors(nodes, [(0, 1, 1.0)]))[0][1].item() == -1.0  # 완전 기각은 정확히 -1


@needs_torch
def test_batch_dims():
    import torch
    torch.manual_seed(0)
    n = 6
    v = torch.rand(2, 3, n, dtype=torch.float64) * 2 - 1
    q = torch.rand(n, dtype=torch.float64)
    low = torch.ones(n, n, dtype=torch.bool).tril(-1)
    fc = torch.rand(2, 3, n, n, dtype=torch.float64) * low
    fx = torch.rand(3, n, n, dtype=torch.float64) * low   # 배치 하나를 브로드캐스트
    verdict, applicability = evaluate_tensor(v, q, fc, fx)
    assert verdict.shape == applicability.shape == (2, 3, n)
    for b in range(2):
        for c in range(3):
            one, app = evaluate_tensor(v[b, c], q, fc[b, c], fx[c])
            assert torch.allclose(verdict[b, c], one, rtol=0, atol=1e-15)
            assert torch.allclose(applicability[b, c], app, rtol=0, atol=1e-15)
    lv, _ = evaluate_tensor(v, q, fc, fx, by_level=True)
    assert torch.allclose(lv, verdict, rtol=0, atol=1e-15)


@needs_torch
def test_gradients():
    import torch
    torch.manual_seed(1)
    n = 5
    i, j = torch.tril_indices(n, n, -1)
    v = (torch.rand(n, dtype=torch.float64) * 1.6 - 0.8).requires_grad_()
    q = (torch.rand(n, dtype=torch.float64) * 0.8 + 0.1).requires_grad_()
    wc = (torch.rand(len(i), dtype=torch.float64) * 0.8 + 0.1).requires_grad_()
    wx = (torch.rand(len(i), dtype=torch.float64) * 0.8 + 0.1).requires_grad_()

    def run(v, q, wc, wx):  # 아래 삼각 칸만 흔든다(위 삼각은 0이어야 한다)
        fc = torch.zeros(n, n, dtype=torch.float64).index_put((i, j), wc)
        fx = torch.zeros(n, n, dtype=torch.float64).index_put((i, j), wx)
        return evaluate_tensor(v, q, fc, fx)[0]

    assert torch.autograd.gradcheck(run, (v, q, wc, wx))
    # 완전 기각(F · a = 1)에서도 값과 기울기가 유한하다
    v1 = torch.ones(3, dtype=torch.float32, requires_grad=True)
    fx1 = torch.tensor([[0, 0, 0], [1.0, 0, 0], [0, 1.0, 0]], requires_grad=True)
    verdict, _ = evaluate_tensor(v1, torch.ones(3), torch.zeros(3, 3), fx1)
    assert verdict.tolist() == [1.0, -1.0, 1.0]
    verdict.sum().backward()
    assert torch.isfinite(v1.grad).all() and torch.isfinite(fx1.grad).all()


@needs_torch
def test_rejects_bad_input():
    import torch
    n = 3
    v, q = torch.zeros(n), torch.ones(n)
    ok = torch.zeros(n, n)
    for bad in (torch.eye(n) * 0.5, torch.ones(n, n).triu(1) * 0.5):
        with pytest.raises(ValueError, match="strictly lower triangular"):
            evaluate_tensor(v, q, bad, ok)
        with pytest.raises(ValueError, match="strictly lower triangular"):
            evaluate_tensor(v, q, ok, bad)
    with pytest.raises(ValueError, match="force must be between"):
        evaluate_tensor(v, q, torch.tensor([[0, 0, 0], [1.5, 0, 0], [0, 0, 0]]), ok)
    with pytest.raises(ValueError, match="qualifier must be between"):
        evaluate_tensor(v, torch.full((n,), 2.0), ok, ok)
    with pytest.raises(ValueError, match="rule verdict must be between"):
        evaluate_tensor(torch.full((n,), float("nan")), q, ok, ok)
    with pytest.raises(ValueError, match="shapes"):
        evaluate_tensor(v, q, torch.zeros(n, n + 1), ok)


def test_import_does_not_need_torch():
    code = "import sys, toulmin; print('torch' in sys.modules)"
    out = subprocess.run([sys.executable, "-c", code], capture_output=True, text=True, check=True)
    assert out.stdout.strip() == "False"
