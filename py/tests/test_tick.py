import pytest

from toulmin import EvalOption, Graph, MapContext, tick


def claim(name, source, delta):
    graph = Graph(name)
    graph.rule(lambda c, b: (c.get("judgments")[source]["verdict"] + delta, name))
    return graph


def test_synchronous_phases():
    a, b = claim("a", "b", .25), claim("b", "a", .5)
    stops = [claim("stop", "a", 0), claim("other", "stop", 0)]
    for graphs in ([a, b], [b, a]):
        ctx = MapContext()
        for expected in [(.25, .5, .25, 0), (.75, .75, .75, .25)]:
            rows = tick(ctx, graphs, stops, {"stop": EvalOption(trace=True)})
            records = ctx.get("judgments")
            assert (records["a"]["verdict"], records["b"]["verdict"],
                    rows["stop"].verdict, rows["other"].verdict) == expected
            assert rows["stop"].trace and rows["stop"].evidence == "stop"


@pytest.mark.parametrize("base,op,args,expected", [
    (.5, "weaken", (.2, .1), [.5, .4, .33, .281]),
    (.5, "weaken", (.2, 0, .35), [.5, .4, .35, .35]),
    (.5, "strengthen", (.2, 0, .7), [.5, .6, .7, .7]),
    (1, "strengthen", (.2, 0), [1, 1.2, 1.44, 1.728, 2, 2]),
    (1, "strengthen", (.2, 0, 1.3), [1, 1.2, 1.3]),
])
def test_compound(base, op, args, expected):
    graph = Graph("g")
    root = graph.rule(lambda c, b: (0, None))
    source = graph.rule(lambda c, b: (1, None))
    source.supports(root, base)
    getattr(source, op)(root, *args)
    for trace in (False, True):
        ctx = MapContext()
        previous = 0
        for force in expected:
            tick(ctx, [graph], [claim("s", "g", 0)], {"g": EvalOption(trace=trace, retention=.6)})
            row = ctx.get("judgments")["g"]["results"][0]
            previous = .6 * previous + .4 * force / (1 + force)
            assert row.verdict == pytest.approx(previous)
            if trace:
                assert row.tick_trace.edges[0].current == pytest.approx(force)
    assert graph.evaluate(MapContext())[0] == pytest.approx(base / (1 + base))


def test_saturated_gate_and_failed_tick():
    graph, ctx = Graph("g"), MapContext()
    root = graph.rule(lambda c, b: (1, c.set("leak", 1)))
    gate = graph.except_(lambda c, b: (1, None))
    gate.attacks(root)
    gate.strengthen(root, .2, 0)
    stop = claim("s", "g", 0)
    with pytest.raises(ValueError):
        tick(ctx, [graph], [stop], {"s": EvalOption(retention=1.2)})
    assert ctx.get("judgments") is None and ctx.get("leak") is None
    for _ in range(2):
        tick(ctx, [graph], [stop])
    row = ctx.get("judgments")["g"]["results"][0]
    assert (row.verdict, row.applicability) == (-1, 0)
