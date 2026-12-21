import math

import pytest

from tangine import EvalMethod, EvalOption, Graph, MapContext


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
        expected = [1, -.1 / 2.2]
        assert sorted(t.verdict for t in entries) == pytest.approx(sorted([0, v, *expected]), abs=1e-11)
        assert proof == "claim"
        assert v == pytest.approx(.2, abs=1e-11)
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
    expected = math.sqrt(2) - 1
    with pytest.raises(RuntimeError, match="closed"):
        g.evaluate(MapContext(), opt)
    c = g.rule(lambda ctx, specs: (1, None))
    a.attacks(c, .5)
    verdict, _, trace = g.evaluate_trace(MapContext(), opt)
    assert len(trace) == 3
    assert verdict == pytest.approx(2 / (1 + .5*expected) - 1, abs=1e-11)


def test_self_attack_dispatch():
    calls = []
    g = Graph("self")
    a = g.rule(lambda ctx, specs: (1, calls.append("rule")))
    a.run_on(lambda node, trace: calls.append("handler"))
    a.attacks(a)
    a.attacks(g.rule(lambda c, b: (1., None)))
    with pytest.raises(RuntimeError, match="did not converge"):
        g.run(MapContext(), EvalOption(EvalMethod.RECURSIVE, n=100))
    assert calls == ["rule"]
    result = g.run(MapContext(), EvalOption(EvalMethod.RECURSIVE, alpha=2, n=2)).trace.all()[0]
    h = result.verdict
    assert h == pytest.approx((2 - h*h) / (2 + h*h), abs=1e-11)
    assert calls == ["rule", "rule", "handler"]


def test_dag_normalization():
    g = Graph("dag")
    a = g.rule(lambda ctx, specs: (1, None))
    g.counter(lambda ctx, specs: (0, None)).attacks(a, .5)
    g.except_(lambda ctx, specs: (1, None)).attacks(a, .25)
    assert g.evaluate(MapContext(), EvalOption(alpha=2, n=2))[0] == pytest.approx(.5)
    assert g.evaluate(MapContext())[0] == pytest.approx(.5)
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


@pytest.mark.parametrize("base,pro,con,alpha,n,want", [
    (-1, 1, 0, 1, 1, 0), (-.5, 1, 0, 1, 1, .25),
    (0, 1, 1, 1, 1, 0), (.5, -.3, -.1, 1, .5, .5),
    (0, .5, 1, 2, 2, -.75 / 3.25), (0, 1, 0, 5e-324, 1, 1),
])
def test_support(base, pro, con, alpha, n, want):
    g = Graph("support")
    target = g.rule(lambda c, b: (base, "claim"))
    g.rule(lambda c, b: (pro, "pro")).supports(target)
    g.counter(lambda c, b: (con, "con")).attacks(target)
    for method in (EvalMethod.MATRIX, EvalMethod.RECURSIVE):
        opt = EvalOption(method, alpha=alpha, n=n)
        v, evidence, trace = g.evaluate_trace(MapContext(), opt)
        assert v == pytest.approx(want, abs=1e-12)
        assert evidence == "claim" and len(trace) == 3
        assert next(t for t in trace if t.evidence == "claim").activated
        assert g.run(MapContext(), opt).results[0].verdict == v


@pytest.mark.parametrize("mixed", [False, True])
def test_support_cycle(mixed):
    calls = []
    g = Graph("feedback")
    a = g.rule(lambda c, b: (.5, calls.append("a") or "a"))
    b = g.rule(lambda c, b: (.4, calls.append("b") or "b"))
    a.supports(b, .5)
    b.supports(g.rule(lambda c, b: (0, "claim")))
    (b.attacks if mixed else b.supports)(a, .25)
    with pytest.raises(RuntimeError, match="cycle"):
        g.evaluate(MapContext())
    assert not calls
    v, _, trace = g.evaluate_trace(MapContext(), EvalOption(EvalMethod.RECURSIVE))
    assert sorted(calls) == ["a", "b"]
    values = {t.evidence: t.verdict for t in trace}
    x, y = values["a"], values["b"]
    assert x * (1 + .25*y) == pytest.approx(.5 + (-.25 if mixed else .25)*y, abs=1e-11)
    assert y * (1 + .5*x) == pytest.approx(.4 + .5*x, abs=1e-11)
    assert v == pytest.approx(y / (1 + y), abs=1e-11)


def test_support_validation_and_silent_source():
    g = Graph("silent")
    target = g.rule(lambda c, b: (-1, None))
    source = g.rule(lambda c, b: (0, None))
    for force in (-1, 2, math.nan):
        with pytest.raises(ValueError):
            source.supports(target, force)
    source.supports(target)
    assert not g.run(MapContext()).results
    source.supports(target)
    with pytest.raises(ValueError, match="duplicate"):
        g.evaluate(MapContext())


def test_zero_force_support_keeps_inactive_target_lazy():
    calls = []
    g = Graph("inactive")
    target = g.rule(lambda c, b: (-1, None))
    g.rule(lambda c, b: (1, calls.append("source"))).supports(target, 0)
    for method in (EvalMethod.MATRIX, EvalMethod.RECURSIVE):
        v, _, trace = g.evaluate_trace(MapContext(), EvalOption(method))
        assert v == -1 and len(trace) == 1
        assert not calls
