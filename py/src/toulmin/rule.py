from __future__ import annotations
import math
from typing import TYPE_CHECKING, Any

from toulmin.attack_force import attack_force
from toulmin.rule_id import rule_id

if TYPE_CHECKING:
    from toulmin.graph import Graph
    from toulmin.types import Spec


class Rule:
    def __init__(self, id: str, graph: Graph, idx: int, fn: Any) -> None:
        self.id = id
        self._graph = graph
        self._idx = idx
        self._fn = fn
        self._quantifier = ""

    def attacks(self, target: Rule, force: float = 1.0) -> None:
        self._connect(target, force, False)

    def supports(self, target: Rule, force: float = 1.0) -> None:
        """Contribute positive verdicts to the target's support."""
        self._connect(target, force, True)

    def weaken(self, target: Rule, decay: float, recovery: float, floor: float = 0) -> None:
        self._rates(target, attack_force(decay), recovery, floor, 1)

    def strengthen(self, target: Rule, growth: float, recovery: float, ceiling: float = 2) -> None:
        self._rates(target, -attack_force(growth), recovery, 0, ceiling)

    def _rates(self, target, decay, recovery, floor, ceiling):
        if isinstance(target, Rule) and target._graph is self._graph:
            for edge in reversed(self._graph.defeats):
                if (edge.source_index, edge.target_index) == (self._idx, target._idx):
                    if edge.rates is not None or not attack_force(floor) <= edge.force <= ceiling <= 2 or isinstance(ceiling, bool):
                        raise ValueError("duplicate tick rates or invalid force bounds")
                    edge.rates = decay, attack_force(recovery), floor, ceiling
                    return
        raise ValueError("wire edge before setting tick rates")

    def _connect(self, target: Rule, force: float, support: bool) -> None:
        if not isinstance(target, Rule) or self._graph is not target._graph:
            raise ValueError("edge endpoints must belong to the same graph")
        from toulmin.defeat_edge import DefeatEdge
        f = attack_force(force)
        self._graph.defeats.append(DefeatEdge(from_=self.id, to=target.id, source_index=self._idx, target_index=target._idx, force=f, support=support))

    def supersedes(self, target: Rule) -> None:
        """이 규칙이 target을 크리스프하게 배제(supersede)한다는 간선을 선언한다.

        이 규칙의 적용도 a_eff > 0일 때만 배제한다. 적용도에는 지원과 예외 게이트를
        반영하고 반박(counter)은 반영하지 않는다.
        strict 규칙은 a_eff = (v+1)/2다. 예외가 이 규칙을 완전히 막으면 배제도 풀린다.
        간선은 판정 순회에 들어가지 않고 TraceEntry.excluded만 정한다.
        """
        if not isinstance(target, Rule) or self._graph is not target._graph:
            raise ValueError("edge endpoints must belong to the same graph")
        from toulmin.defeat_edge import DefeatEdge
        self._graph.supersedes.append(DefeatEdge(from_=self.id, to=target.id, source_index=self._idx, target_index=target._idx))

    def with_spec(self, spec: Spec) -> Rule:
        spec.validate()
        meta = self._graph.rules[self._idx]
        meta.specs.append(spec)
        return self._refresh_id()

    def all(self, collection: str, item: str) -> Rule:
        """Return the minimum verdict, +1 for an empty collection."""
        return self._quantify("All", collection, item)

    def any(self, collection: str, item: str) -> Rule:
        """Return the maximum verdict, -1 for an empty collection."""
        return self._quantify("Any", collection, item)

    def _quantify(self, mode: str, collection: str, item: str) -> Rule:
        from toulmin.context import MapContext
        from toulmin.to_verdict import to_verdict
        from toulmin.types import EvalResult

        if self._quantifier or not collection or not item:
            raise ValueError("expected one quantifier with nonempty keys")
        meta = self._graph.rules[self._idx]
        fn = meta.fn

        def evaluate(ctx, backing):
            items = ctx.get(collection)
            if not isinstance(items, (list, tuple)):
                raise TypeError(f"{collection} must be a list or tuple")
            evidence = []
            value = 1.0 if mode == "All" else -1.0
            reduce = min if mode == "All" else max
            for i, x in enumerate(items):
                child = MapContext(ctx)
                child.set(item, x)
                try:
                    score, proof = fn(child, backing)
                    score = to_verdict(score)
                except Exception as exc:
                    raise ValueError(f"{collection}[{i}]: {exc}") from exc
                evidence.append(EvalResult(f"{collection}[{i}]", score, proof, (score+1)/2))
                value = reduce(value, score)
            return value, evidence

        self._quantifier = f"#{mode}({collection!r},{item!r})"
        meta.fn = evaluate
        return self._refresh_id()

    def _refresh_id(self) -> Rule:
        meta = self._graph.rules[self._idx]
        new_id = rule_id(self._fn, meta.specs) + self._quantifier
        meta.name = new_id
        self.id = new_id
        self._graph.roles = {r.name: role for r, role in zip(self._graph.rules, self._graph._roles)}
        for edge in [*self._graph.defeats, *self._graph.supersedes]:
            if edge.source_index == self._idx:
                edge.from_ = new_id
            if edge.target_index == self._idx:
                edge.to = new_id
        return self

    def qualifier(self, q: float) -> Rule:
        if math.isnan(q) or q < 0.0 or q > 1.0:
            raise ValueError("toulmin: qualifier must be between 0.0 and 1.0")
        self._graph.rules[self._idx].qualifier = q
        return self

    def run_on(self, h: Any) -> "Rule":
        self._graph.rules[self._idx].run_on = h
        return self

    def run(self, g: Any) -> "Rule":  # g: Graph — Active면 Run할 하위 그래프
        from toulmin.graph import Graph
        if not isinstance(g, Graph):
            raise ValueError("toulmin: run requires a non-None sub-graph")
        self._graph.rules[self._idx].run_graph = g
        return self
