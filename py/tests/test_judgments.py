import pytest
from tangine import Graph, MapContext, EvalOption


def test_judgments():
    def first(ctx, specs):
        return 0.25, "one"

    def second(ctx, specs):
        return 1, "two"

    ctx = MapContext()
    graph = Graph("a")
    graph.rule(first)
    other = Graph("b")
    other.rule(second)
    opt = EvalOption()
    verdict, evidence, trace = graph.evaluate_trace(ctx, opt)
    assert not opt.trace
    assert (verdict, evidence) == (.25, "one")
    trace_name = trace[0].name
    trace[0].name = "changed after evaluation"
    assert other.evaluate(ctx) == (1., "two")
    records = ctx.get("judgments")
    assert records["a"]["verdict"] == .25
    assert records["b"]["verdict"] == 1
    assert records["a"]["results"][0].trace[0].name == trace_name
    records["a"]["results"][0].trace[0].name = "changed after read"
    assert ctx.get("judgments")["a"]["results"][0].trace[0].name == trace_name
    assert [row.evidence for row in records["a"]["results"]] == ["one"]
    with pytest.raises(ValueError):
        ctx.set("judgments", {})
    child = MapContext(ctx)
    local = Graph("a")
    local.rule(second)
    local.evaluate(child)
    assert ctx.get("judgments")["a"]["verdict"] == .25


@pytest.mark.parametrize("method", ["evaluate", "evaluate_trace", "run"])
@pytest.mark.parametrize("kind", ["empty", "split", "counter", "duplicate", "supersede"])
def test_invalid_graph_before_callbacks(method, kind):
    ctx = MapContext()
    calls = []
    g = Graph("invalid")
    if kind != "empty":
        a = g.counter(lambda c, b: (1., calls.append("a")))
        if kind != "counter":
            b = g.rule(lambda c, b: (1., calls.append("b")))
            if kind != "split":
                a.attacks(b)
                if kind == "duplicate":
                    a.attacks(b, .5)
                else:
                    a.supersedes(b)
                    a.supersedes(b)
    with pytest.raises(ValueError):
        getattr(g, method)(ctx)
    assert calls == []
    assert ctx.get("judgments") is None


def test_identity_changes_preserve_roles_and_endpoints():
    from tangine import InSpec

    def fn(c, backing):
        return 1., "yes"

    g = Graph("same")
    a = g.rule(fn)
    b = g.counter(fn)
    b.attacks(a)
    b.supersedes(a)
    a.with_spec(InSpec("key", value="a"))
    b.with_spec(InSpec("key", value="b"))
    verdict, proof, trace = g.evaluate_trace(MapContext())
    assert (verdict, proof) == (0., "yes")
    assert [(t.role, t.excluded) for t in trace] == [("rule", True), ("counter", False)]


def test_failed_evaluation_preserves_last_judgment():
    ctx = MapContext()
    g = Graph("save")
    g.rule(lambda c, b: (-1., "inactive"))
    assert g.evaluate(ctx) == (-1., "inactive")
    g.rule(lambda c, b: (1., None))
    with pytest.raises(ValueError):
        g.evaluate(ctx)
    assert ctx.get("judgments")["save"]["results"][0].evidence == "inactive"
