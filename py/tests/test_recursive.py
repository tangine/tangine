import math

import pytest

from toulmin import EvalMethod, EvalOption, Graph, MapContext


def test_asymmetric_go_parity():
    g = Graph("pair")
    a = g.rule(lambda ctx, specs: (1, None))
    b = g.rule(lambda ctx, specs: (.4, None))
    e = g.except_(lambda ctx, specs: (0, None))
    a.attacks(b, .7)
    b.attacks(a, .3)
    e.attacks(a, .25)
    a.attacks(g.rule(lambda c, b: (1., "claim")))
    for trace in (True, False):
        opt = EvalOption(EvalMethod.RECURSIVE, trace=trace, alpha=1.5, n=2)
        v, proof, entries = g.evaluate_trace(MapContext(), opt)
        expected = [.6568494870400758, .0603911498607137]
        assert sorted(t.verdict for t in entries) == pytest.approx(sorted([0, v, *expected]), abs=1e-11)
        assert proof == "claim"
        assert v == pytest.approx(2/(1+((expected[0]+1)/2)**2/1.5)-1, abs=1e-11)
        assert g.evaluate(MapContext(), opt) == (v, proof)
        assert g.run(MapContext(), opt).results[0].verdict == v
    with pytest.raises(RuntimeError, match="cycle"):
        g.evaluate(MapContext())


def test_recursive_internal_and_self():
    g = Graph("cycle")
    a = g.rule(lambda ctx, specs: (1, None))
    b = g.rule(lambda ctx, specs: (1, None))
    a.attacks(b)
    b.attacks(a)
    opt = EvalOption(EvalMethod.RECURSIVE, duration=True)
    expected = math.sqrt(5) - 2
    with pytest.raises(RuntimeError, match="closed"):
        g.evaluate(MapContext(), opt)
    c = g.rule(lambda ctx, specs: (1, None))
    a.attacks(c, .5)
    verdict, _, trace = g.evaluate_trace(MapContext(), opt)
    assert len(trace) == 3
    assert verdict == pytest.approx(2 / (1 + .25*(expected+1)) - 1, abs=1e-11)


def test_self_attack_dispatch():
    calls = []
    g = Graph("self")
    a = g.rule(lambda ctx, specs: (1, calls.append("rule")))
    a.run_on(lambda node, trace: calls.append("handler"))
    a.attacks(a)
    a.attacks(g.rule(lambda c, b: (1., None)))
    with pytest.raises(RuntimeError, match="did not converge"):
        g.run(MapContext(), EvalOption(EvalMethod.RECURSIVE, n=5))
    assert calls == ["rule"]
    result = g.run(MapContext(), EvalOption(EvalMethod.RECURSIVE, alpha=2, n=2)).trace.all()[0]
    h = (1 + result.verdict) / 2
    assert h == pytest.approx(1 / (1 + h*h/2), abs=1e-11)
    assert calls == ["rule", "rule", "handler"]


def test_dag_normalization():
    g = Graph("dag")
    a = g.rule(lambda ctx, specs: (1, None))
    g.counter(lambda ctx, specs: (0, None)).attacks(a, .5)
    g.except_(lambda ctx, specs: (1, None)).attacks(a, .25)
    assert g.evaluate(MapContext(), EvalOption(alpha=2, n=2))[0] == pytest.approx(1.5/1.0625-1)
    assert g.evaluate(MapContext())[0] == pytest.approx(1.5/1.25-1)
    for key in ("alpha", "n"):
        for value in (-1, math.inf, math.nan):
            with pytest.raises(ValueError):
                g.evaluate(MapContext(), EvalOption(**{key: value}))


def test_cycles_forbidden():
    for kind in ("exception", "priority", "run"):
        g = Graph(kind)
        a = g.rule(lambda ctx, specs: (1, None))
        e = g.except_(lambda ctx, specs: (1, None))
        if kind == "exception":
            e.attacks(a)
            a.attacks(e)
        elif kind == "priority":
            e.supersedes(a)
            a.supersedes(e)
        else:
            a.run(g)
        with pytest.raises(RuntimeError, match="cycle"):
            g.run(MapContext(), EvalOption(EvalMethod.RECURSIVE))
