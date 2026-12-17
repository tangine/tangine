import pytest
from toulmin import Graph, MapContext, InSpec


def test_quantifiers():
    ctx = MapContext()
    ctx.set("xs", [.25, .75])
    ctx.set("x", 10)
    ctx.set("factor", 1)

    def score(c, backing):
        factor = c.get("factor")
        c.set("factor", 0)
        return c.get("x") * factor, c.get("x")

    g = Graph("q")
    g.rule(score).all("xs", "x").with_spec(InSpec("n", value=1))
    h = Graph("any")
    h.rule(score).any("xs", "x")
    results = g.evaluate(ctx)
    assert (results[0], h.evaluate(ctx)[0]) == (.25, .75)
    assert results[1][1].evidence == .75
    assert ctx.get("x") == 10 and ctx.get("factor") == 1
    ctx.set("xs", [])
    assert (g.evaluate(ctx)[0], h.evaluate(ctx)[0]) == (1, -1)
    ctx.set("xs", [1, 2])
    with pytest.raises(RuntimeError, match=r"xs\[1\]"):
        g.evaluate(ctx)
    ctx.set("xs", "abc")
    with pytest.raises(RuntimeError):
        g.evaluate(ctx)
