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
    for trace in (True, False):
        opt = EvalOption(EvalMethod.RECURSIVE, trace=trace, alpha=1.5, n=2)
        results = g.evaluate(MapContext(), opt)
        assert [r.applicability for r in results] == [.875, .7]
        expected = [.6568494870400758, .0603911498607137]
        assert [r.verdict for r in results] == pytest.approx(expected, abs=1e-11)
        assert [r.verdict for r in g.run(MapContext(), opt).results] == pytest.approx(expected, abs=1e-11)
        if trace:
            assert len(results[0].trace) == 3
            assert sorted(t.verdict for t in results[0].trace) == pytest.approx([0, *reversed(expected)], abs=1e-11)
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
    assert [r.verdict for r in g.evaluate(MapContext(), opt)] == pytest.approx([expected]*2, abs=1e-11)
    c = g.rule(lambda ctx, specs: (1, None))
    a.attacks(c, .5)
    result, = g.evaluate(MapContext(), opt)
    assert len(result.trace) == 3
    assert result.verdict == pytest.approx(2 / (1 + .25*(expected+1)) - 1, abs=1e-11)


def test_self_attack_dispatch():
    calls = []
    g = Graph("self")
    a = g.rule(lambda ctx, specs: (1, calls.append("rule")))
    a.run_on(lambda node, trace: calls.append("handler"))
    a.attacks(a)
    with pytest.raises(RuntimeError, match="did not converge"):
        g.run(MapContext(), EvalOption(EvalMethod.RECURSIVE, n=5))
    assert calls == ["rule"]
    result, = g.run(MapContext(), EvalOption(EvalMethod.RECURSIVE, alpha=2, n=2)).results
    h = (1 + result.verdict) / 2
    assert h == pytest.approx(1 / (1 + h*h/2), abs=1e-11)
    assert calls == ["rule", "rule", "handler"]


def test_dag_normalization():
    g = Graph("dag")
    a = g.rule(lambda ctx, specs: (1, None))
    g.counter(lambda ctx, specs: (0, None)).attacks(a, .5)
    g.except_(lambda ctx, specs: (1, None)).attacks(a, .25)
    assert g.evaluate(MapContext(), EvalOption(alpha=2, n=2))[0].verdict == pytest.approx(1.5/1.0625-1)
    assert g.evaluate(MapContext())[0].verdict == pytest.approx(1.5/1.25-1)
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
