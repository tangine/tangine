from __future__ import annotations
import time
import math
from dataclasses import replace
from typing import Any

from toulmin.context import MapContext, _snapshot
from toulmin.types import TickTrace, TickEdgeTrace
from toulmin.types import (
    Context, EvalMethod, EvalOption, EvalResult, Strength, TraceEntry,
    RunResult,
)
from toulmin.trace import Trace
from toulmin.defeat_edge import DefeatEdge
from toulmin.rule_meta import RuleMeta
from toulmin.specs import Specs
from toulmin.rule import Rule
from toulmin.rule_id import rule_id
from toulmin.short_name import short_name
from toulmin.to_verdict import to_verdict
from toulmin.detect_cycle import detect_cycle
from toulmin.detect_run_cycle import _walk_run_graphs


run_max_depth = 64  # 깊이 백스톱


class Graph:
    def __init__(self, name: str) -> None:
        self.name = name
        self._roles = []
        self.rules: list[RuleMeta] = []
        self.roles: dict[str, str] = {}
        self.defeats: list[DefeatEdge] = []
        self.supersedes: list[DefeatEdge] = []  # 배제 간선(force 미사용)

    def rule(self, fn: Any) -> Rule:
        return self._register(fn, Strength.DEFEASIBLE, "rule")

    def counter(self, fn: Any) -> Rule:
        return self._register(fn, Strength.DEFEASIBLE, "counter")

    def except_(self, fn: Any) -> Rule:
        return self._register(fn, Strength.DEFEATER, "except")

    def _register(self, fn: Any, strength: Strength, role: str) -> Rule:
        import inspect
        try:
            inspect.signature(fn).bind(None, None)
        except (ValueError, TypeError) as exc:
            raise ValueError("expected a rule callable accepting ctx and backing") from exc
        rid = rule_id(fn, [])
        self._roles.append(role)
        idx = len(self.rules)
        self.rules.append(RuleMeta(
            name=rid, qualifier=1.0, strength=int(strength),
            defeats=[], specs=Specs(), fn=fn,
        ))
        self.roles[rid] = role
        return Rule(rid, self, idx, fn)

    def evaluate(self, ctx: Context, option: EvalOption | None = None) -> tuple[float, Any]:
        """Return the single claim verdict and its own evidence."""
        row = self._claim(ctx, _resolve_option(option))
        return row.verdict, row.evidence

    def evaluate_trace(self, ctx: Context, option: EvalOption | None = None) -> tuple[float, Any, list[TraceEntry]]:
        """Return the same claim plus a detached trace of this evaluation."""
        row = self._claim(ctx, replace(_resolve_option(option), trace=True))
        return row.verdict, row.evidence, row.trace

    def _claim(self, ctx: Context, option: EvalOption) -> EvalResult:
        if ctx is None:
            raise ValueError("ctx must not be None")
        results, *_ = self._evaluate(ctx, option, full=False)
        verdict = results[0].verdict
        store = getattr(ctx, "_store_judgment", None)
        if store is not None:
            store(self.name, verdict, results)
        else:
            records = dict(ctx.get("judgments", {}))
            records[self.name] = {"verdict": verdict, "results": _snapshot(results)}
            ctx.set("judgments", records)
        return results[0]

    def run(self, ctx: Context, option: EvalOption | None = None) -> RunResult:
        if ctx is None:
            raise ValueError("ctx must not be None")
        opt = _resolve_option(option)
        err = _walk_run_graphs(self, opt)
        if err is not None:
            raise RuntimeError(f"toulmin: {err}")
        opt = replace(opt, trace=False, duration=False)  # 강제 off
        return self._run_depth(ctx, opt, 0)

    def _run_depth(self, ctx: Context, opt: EvalOption, depth: int) -> RunResult:
        if depth > run_max_depth:
            raise RuntimeError(
                f"toulmin: run depth exceeded {run_max_depth} "
                "(possible runaway composition)"
            )
        results, active, verdict_cache, evidence, rule_verdict, excluded = (
            self._evaluate(ctx, opt, full=True)
        )

        # 디스패치 전 1회 — 전 노드 TraceEntry를 등록 순서로 조립
        # (인덱스 i ↔ self.rules[i] 구조적 보장)
        entries: list[TraceEntry] = []
        for r in self.rules:
            entries.append(TraceEntry(
                name=short_name(r.name),
                role=self.roles.get(r.name, "rule"),
                activated=active.get(r.name, False),
                rule_verdict=rule_verdict.get(r.name, -1.0),
                qualifier=r.qualifier,
                verdict=verdict_cache.get(r.name, 0.0),
                evidence=evidence.get(r.name),
                ground=ctx,
                specs=r.specs,
                excluded=r.name in excluded,
            ))

        tr = Trace(entries, ctx)

        for i, e in enumerate(entries):
            meta = self.rules[i]            # 인덱스 대응
            active_flag = e.activated and e.verdict > 0  # Active 하나만 발화
            if not active_flag:
                continue
            # (a) run_on 핸들러 — 먼저
            if meta.run_on is not None:
                try:
                    meta.run_on(e, tr)
                except Exception as exc:
                    raise RuntimeError(
                        f'run_on "{e.name}": {exc}'
                    ) from exc
            # (b) 실행 간선 — Active면 하위 그래프 Run (ctx 아래로, depth+1)
            if meta.run_graph is not None:
                try:
                    meta.run_graph._run_depth(ctx, opt, depth + 1)
                except Exception as exc:
                    raise RuntimeError(
                        f'run "{e.name}" → "{meta.run_graph.name}": {exc}'
                    ) from exc
        return RunResult(results=results, trace=tr)

    def _prepare(self, opt: EvalOption):
        """Validate the wiring and collect evaluation inputs without invoking rules."""
        # Build eval maps
        fn_map: dict[str, Any] = {}
        qual_map: dict[str, float] = {}
        str_map: dict[str, int] = {}
        specs_map: dict[str, list[Any]] = {}
        edges: dict[str, list[str]] = {}
        forces: dict[str, list[float]] = {}  # forces[to][i] = edges[to][i]의 F

        for r in self.rules:
            fn_map[r.name] = r.fn
            qual_map[r.name] = r.qualifier
            str_map[r.name] = r.strength
            specs_map[r.name] = r.specs

        if len(fn_map) != len(self.rules):
            raise ValueError("duplicate rule registration")
        for links in (self.defeats, self.supersedes):
            seen = set()
            for link in links:
                key = link.from_, link.to
                if link.from_ not in fn_map or link.to not in fn_map:
                    raise ValueError("unknown edge endpoint")
                if key in seen:
                    raise ValueError("duplicate directed edge")
                seen.add(key)

        for d in self.defeats:
            edges.setdefault(d.to, []).append(d.from_)
            forces.setdefault(d.to, []).append(d.force)

        # Cycle detection
        cycle_err = detect_cycle(edges)
        if cycle_err and opt.method != EvalMethod.RECURSIVE:
            raise RuntimeError(cycle_err)

        # 배제 간선: target → 배제자 목록. 순회에 들어가지 않으며 순환은 작성 오류
        supersede_by: dict[str, list[str]] = {}
        supersede_adj: dict[str, list[str]] = {}
        for s in self.supersedes:
            supersede_by.setdefault(s.to, []).append(s.from_)
            supersede_adj.setdefault(s.from_, []).append(s.to)
        sup_cycle_err = detect_cycle(supersede_adj)
        if sup_cycle_err:
            raise RuntimeError(f"toulmin: supersede {sup_cycle_err}")

        # Attacker set
        attacker_set: set[str] = set()
        for attackers in edges.values():
            for a in attackers:
                attacker_set.add(a)

        cycles = _components(edges, fn_map) if cycle_err else {}
        if cycles:
            for name in cycles:
                if str_map[name] == Strength.DEFEATER or self.roles.get(name) == "except":
                    raise RuntimeError(f"exception in defeat cycle at {name}")
            # Only a component attacking another component is internal.
            internal = {cycles[a] for t, attackers in edges.items() for a in attackers
                        if a in cycles and cycles[a] is not cycles.get(t)}
            if any(group not in internal for group in cycles.values()):
                raise RuntimeError("closed attack cycle without a path to the claim")

        terminals = set(fn_map) - attacker_set
        if len(terminals) != 1:
            raise ValueError(f"expected exactly one claim, found {len(terminals)}")
        claim = terminals.pop()
        if self.roles.get(claim) != "rule" or str_map[claim] == Strength.DEFEATER:
            raise ValueError("claim must be a general rule")
        return fn_map, qual_map, str_map, specs_map, edges, forces, supersede_by, cycles, claim

    def _evaluate(
        self, ctx: Context, opt: EvalOption, full: bool, current=None
    ) -> tuple[
        list[EvalResult], dict[str, bool], dict[str, float], dict[str, Any],
        dict[str, float], set[str],
    ]:
        fn_map, qual_map, str_map, specs_map, edges, forces, supersede_by, cycles, claim = self._prepare(opt)
        if current is not None:
            forces = {}
            for edge, force in zip(self.defeats, current):
                forces.setdefault(edge.to, []).append(force)
        alpha, exponent = opt.alpha or 1.0, opt.n or 1.0

        # Eval state
        ran: set[str] = set()
        active: dict[str, bool] = {}          # 파생값: rule_verdict > -1
        rule_verdict: dict[str, float] = {}   # 규칙 함수 자신의 v ∈ [-1, 1]
        applicability: dict[str, float] = {}  # a_eff
        evidence: dict[str, Any] = {}
        verdict_cache: dict[str, float] = {}
        trace_entries: list[TraceEntry] = []

        supports = {(d.to, d.from_) for d in self.defeats if d.support}
        supported = {d.to for d in self.defeats if d.support and d.force > 0}

        def is_except_attacker(id: str) -> bool:
            # 예외(Except/Defeater)는 곱셈 게이트, 그 밖의 공격자는 반박(분모)
            return (
                str_map.get(id) == Strength.DEFEATER
                or self.roles.get(id) == "except"
            )

        def call_rule(id: str) -> None:
            try:
                raw_v, ev = fn_map[id](ctx, specs_map.get(id, Specs()))
                v = to_verdict(raw_v)
            except Exception as e:
                raise RuntimeError(f'rule "{id}": {e}') from e
            rule_verdict[id] = v
            active[id] = v > -1.0
            evidence[id] = ev

        def equilibrium(id: str, eval_fn: Any) -> tuple[float, float]:
            base = rule_verdict[id]
            pro = con = 0.0
            gate = 1.0
            if str_map[id] != Strength.STRICT:
                for i, source in enumerate(edges.get(id, [])):
                    force = forces[id][i]
                    score = max(0.0, eval_fn(source))
                    if (id, source) in supports:
                        pro += force * score ** exponent
                    elif is_except_attacker(source):
                        gate *= max(0., 1 - force * score)
                    else:
                        con += force * score ** exponent
                if base == -1:
                    active[id] = pro > 0
            rate = alpha + pro + con
            v = (alpha / rate) * base + (pro - con) / rate
            applicability[id] = ((alpha / (alpha + pro)) * ((1 + base) / 2)
                                 + pro / (alpha + pro)) * gate
            q = qual_map[id] * gate
            if q != 1:
                v = q * (1 + v) - 1
            return max(-1.0, min(1.0, v)), rate

        def bind(name: str, trace: bool) -> None:
            if name in ran:
                return
            ran.add(name)
            start = time.perf_counter() if trace and opt.duration else 0.0
            call_rule(name)
            if trace:
                elapsed = time.perf_counter() - start if opt.duration else None
                trace_entries.append(TraceEntry(
                    name=name, role=self.roles[name],
                    activated=active[name], rule_verdict=rule_verdict[name],
                    qualifier=qual_map[name], evidence=evidence[name],
                    specs=specs_map[name], duration=elapsed,
                ))

        def solve(group: tuple[str, ...], trace: bool) -> None:
            for name in group:
                bind(name, trace)
            prev = {name: rule_verdict[name] for name in group}
            external = {
                a: calc(a, trace) for name in group
                if (active[name] or name in supported) and str_map[name] != Strength.STRICT
                for a in edges[name] if a not in prev
            }

            def read(a: str) -> float:
                return prev[a] if a in prev else external[a]

            for _ in range(4096):
                residual = 0.0
                for name in group:
                    if not active[name] and (name not in supported or str_map[name] == Strength.STRICT):
                        verdict_cache[name] = -1.0
                        continue
                    target, rate = equilibrium(name, read)
                    diff = target - prev[name]
                    verdict_cache[name] = prev[name] - math.expm1(-rate) * diff
                    residual = max(residual, abs(diff))
                if residual <= 1e-12:
                    return
                prev.update((k, verdict_cache[k]) for k in group)
            raise RuntimeError(f"rebuttal cycle at {group[0]} did not converge in 4096 rounds")

        def calc(id: str, trace: bool = False) -> float:
            if id in verdict_cache:
                return verdict_cache[id]
            if id in cycles:
                solve(cycles[id], trace)
                return verdict_cache[id]
            if fn_map.get(id) is None:
                return -1.0
            bind(id, trace)
            if not active[id] and (id not in supported or str_map[id] == Strength.STRICT):
                return -1.0
            verdict_cache[id], _ = equilibrium(id, lambda aid: calc(aid, trace))
            return verdict_cache[id]

        def resolve_supersedes() -> set[str]:
            # 보고 전용: 배제자 중 하나라도 a_eff > 0이면 target을 배제한다.
            # 예외 게이트는 반영, 반박은 미반영, 비활성 배제자는 a_eff 0.
            # 배제자는 모두 calc(멱등)하고 단락하지 않는다. 배제된 배제자도 배제권을 유지한다.
            excluded: set[str] = set()
            for target, superseders in supersede_by.items():
                applicable = False
                for frm in superseders:
                    calc(frm)
                    if applicability.get(frm, 0.0) > 0.0:
                        applicable = True
                if applicable:
                    excluded.add(target)
            return excluded

        results: list[EvalResult] = []
        verdict = calc(claim, opt.trace)
        if not full or active[claim]:
            result = EvalResult(
                name=short_name(claim),
                verdict=verdict,
                evidence=evidence[claim],
                applicability=applicability.get(claim, 0.0),
            )
            if opt.trace:
                excluded = resolve_supersedes()
                result.trace = [
                    TraceEntry(
                        name=short_name(t.name),
                        role=t.role,
                        verdict=verdict_cache.get(t.name, 0.0),
                        activated=active[t.name],
                        rule_verdict=t.rule_verdict,
                        qualifier=t.qualifier,
                        evidence=t.evidence,
                        specs=t.specs,
                        duration=t.duration,
                        excluded=t.name in excluded,
                    )
                    for t in trace_entries
                ]
            results.append(result)

        if full:  # run이 trace를 강제 off하므로 calc(non-trace)만 탐
            for r in self.rules:
                if r.name not in ran:
                    calc(r.name)  # 미도달 노드까지 평가

        excluded = resolve_supersedes() if full else set()
        return results, active, verdict_cache, evidence, rule_verdict, excluded


def _resolve_option(opt: EvalOption | None) -> EvalOption:
    if opt is None:
        return EvalOption()
    if opt.method not in (EvalMethod.MATRIX, EvalMethod.RECURSIVE):
        raise ValueError(f"unsupported evaluation method {opt.method}")
    if any(not math.isfinite(x) or x < 0 for x in (opt.alpha, opt.n)):
        raise ValueError("alpha and n must be finite and positive or zero for defaults")
    if not 0 <= opt.retention <= 1:
        raise ValueError('retention must be in [0,1]')
    if opt.duration:
        opt = replace(opt, trace=True)
    return opt


def _components(edges: dict[str, list[str]], nodes: dict[str, Any]) -> dict[str, tuple[str, ...]]:
    # Tarjan SCCs. A singleton needs the solver only for a self-attack.
    index: dict[str, int] = {}
    low: dict[str, int] = {}
    stack: list[str] = []
    pending: set[str] = set()
    cycles: dict[str, tuple[str, ...]] = {}

    def visit(v: str) -> None:
        index[v] = low[v] = len(index)
        stack.append(v)
        pending.add(v)
        for w in edges.get(v, []):
            if w not in index:
                visit(w)
                low[v] = min(low[v], low[w])
            elif w in pending:
                low[v] = min(low[v], index[w])
        if low[v] != index[v]:
            return
        members = []
        while v in pending:
            w = stack.pop()
            pending.remove(w)
            members.append(w)
        if len(members) > 1 or v in edges.get(v, []):
            cycles.update(dict.fromkeys(members, tuple(members)))

    for name in nodes:
        if name not in index:
            visit(name)
    return cycles


def _tick_row(graph, ctx, prior, opt):
    # The plan belongs to the caller. Override forces on a private edge list.
    previous = prior["verdict"]
    rows = prior["results"]
    saved = rows[0]._next_forces if len(rows) == 1 else ()
    current = [
        saved[i] if edge.rates and len(saved) == len(graph.defeats) else edge.force
        for i, edge in enumerate(graph.defeats)
    ]
    results, _, cache, *_ = graph._evaluate(ctx, opt, full=False, current=current)
    row = results[0]
    raw = row.verdict
    row.verdict = opt.retention * previous + (1 - opt.retention) * raw
    forces, edges = [], []
    for edge, f in zip(graph.defeats, current):
        if not edge.rates or edge.rates[:2] == (0, 0):
            forces.append(edge.force)
            continue
        decay, recovery, floor, ceiling = edge.rates
        activation = max(0., cache.get(edge.from_, 0.))
        value = f * (1 - decay * activation) + recovery * (edge.force - f)
        forces.append(max(floor, min(ceiling, value)))
        if opt.trace:
            edges.append(TickEdgeTrace(edge.from_, edge.to, edge.force, f, activation, forces[-1]))
    row._next_forces = tuple(forces)
    if opt.trace:
        row.tick_trace = TickTrace(previous, raw, row.verdict, tuple(edges))
    return row


def tick(ctx: Context, graphs: list[Graph], stops: list[Graph],
         options: dict[str, EvalOption] | None = None) -> dict[str, EvalResult]:
    # Evaluate a synchronous claim phase and stop phase, then publish both.
    if ctx is None or not graphs or not stops:
        raise ValueError("tick requires context, claims and stop graphs")
    options = options or {}
    old = ctx.get("judgments", {})
    if not isinstance(old, dict):
        raise ValueError("invalid tick judgments")
    snapshot = dict(old)
    names = set()
    for graph in [*graphs, *stops]:
        if not graph or not graph.name or graph.name in names:
            raise ValueError("tick requires distinct named graphs")
        names.add(graph.name)
        snapshot.setdefault(graph.name, {"verdict": 0., "results": []})
    if options.keys() - names:
        raise ValueError("unknown tick graph")
    pending = {}
    for group in (graphs, stops):
        phase = {}
        for graph in group:
            local = MapContext(ctx)
            local._judgments = {k: (r["verdict"], r["results"]) for k, r in snapshot.items()}
            opt = _resolve_option(options.get(graph.name))
            row = _tick_row(graph, local, snapshot[graph.name], opt)
            pending[graph.name] = {"verdict": row.verdict, "results": _snapshot([row])}
            phase[graph.name] = row
        snapshot.update(pending)
    if isinstance(ctx, MapContext):
        ctx._judgments.update({k: (r["verdict"], r["results"]) for k, r in pending.items()})
    else:
        ctx.set("judgments", snapshot)
    return phase
