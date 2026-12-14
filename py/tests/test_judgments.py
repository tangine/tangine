import pytest
from toulmin import Graph, MapContext, EvalOption


def test_judgments():
    def first(ctx, specs):
        return 0.25, "one"

    def second(ctx, specs):
        return 1, "two"

    ctx = MapContext()
    graph = Graph("a")
    graph.rule(first)
    graph.rule(second)
    rows = graph.evaluate(ctx, EvalOption(trace=True))
    trace_name = rows[0].trace[0].name
    rows[0].trace[0].name = "changed after evaluation"
    rows[0].evidence = None
    Graph("b").evaluate(ctx)
    records = ctx.get("judgments")
    assert records["a"]["verdict"] == 1
    assert records["b"]["verdict"] == -1
    assert records["a"]["results"][0].trace[0].name == trace_name
    records["a"]["results"][0].trace[0].name = "changed after read"
    assert ctx.get("judgments")["a"]["results"][0].trace[0].name == trace_name
    assert [row.evidence for row in records["a"]["results"]] == ["one", "two"]
    with pytest.raises(ValueError):
        ctx.set("judgments", {})
    child = MapContext(ctx)
    Graph("a").evaluate(child)
    assert ctx.get("judgments")["a"]["verdict"] == 1
