from toulmin import Graph, MapContext, EvalOption


def test_trace_entries():
    g = Graph("test")
    w = g.rule(lambda ctx, specs: (True, "warrant-ev"))
    r = g.counter(lambda ctx, specs: (True, "counter-ev"))
    r.attacks(w)
    _, _, trace = g.evaluate_trace(MapContext(), EvalOption(trace=True))
    assert len(trace) == 2
    assert trace[0].role == "rule"
    assert trace[1].role == "counter"
    assert trace[0].activated is True


def test_duration():
    g = Graph("test")
    g.rule(lambda ctx, specs: (True, None))
    _, _, trace = g.evaluate_trace(MapContext(), EvalOption(duration=True))
    assert trace is not None
    assert trace[0].duration is not None
    assert trace[0].duration >= 0


def test_inactive_in_trace():
    g = Graph("test")
    w = g.rule(lambda ctx, specs: (True, None))
    r = g.counter(lambda ctx, specs: (False, None))
    r.attacks(w)
    _, _, trace = g.evaluate_trace(MapContext(), EvalOption(trace=True))
    assert len(trace) == 2
    assert trace[1].activated is False
