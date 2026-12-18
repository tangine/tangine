import type { Context, RuleFunc, EvalOption, EvalResult, Specs, TraceEntry, RunResult } from "./types.js";
import { Strength, EvalMethod } from "./types.js";
import type { DefeatEdge, SupersedeEdge } from "./defeat-edge.js";
import { wiringErrors, type RuleMeta } from "./rule-meta.js";
import { Rule } from "./rule.js";
import { ruleID } from "./rule-id.js";
import { shortName } from "./short-name.js";
import { detectCycle } from "./detect-cycle.js";
import { detectRunCycle } from "./detect-run-cycle.js";
import { createTrace } from "./trace.js";
import type { TickEdgeTrace } from './types.js';
import { isPlainObject } from './ctx-path.js';
import { publishBatch, publishJudgment } from "./map-context.js";
import { safeCall } from "./safe-call.js";

const runMaxDepth = 64;   // 깊이 백스톱 (모듈 스코프)

const evaluateTick = Symbol();
const nextForces = Symbol();
type TickRow = EvalResult & { [nextForces]?: readonly number[] };
type RecordRow = { verdict: number; results: TickRow[] };

export class Graph {
  [evaluateTick](ctx: Context, prior: RecordRow, opt: Required<EvalOption>): TickRow {
    const saved = prior.results[0]?.[nextForces];
    const strengths = this.defeats.map((edge, i) => edge.rates && saved?.length === this.defeats.length
      ? saved[i] : edge.force);
    const { results, verdictCache } = this._evaluate(ctx, opt, false, strengths);
    const row: TickRow = results[0];
    const raw = row.verdict, previous = prior.verdict;
    row.verdict = opt.retention * previous + (1 - opt.retention) * raw;
    const edges: TickEdgeTrace[] = [];
    row[nextForces] = Object.freeze(this.defeats.map((edge, i) => {
      if (!edge.rates) return edge.force;
      const { decay, recovery, floor, ceiling } = edge.rates;
      if (!decay && !recovery) return edge.force;
      const current = strengths[i], base = edge.force;
      const activation = Math.max(0, verdictCache.get(edge.from) ?? 0);
      const next = Math.max(floor, Math.min(ceiling, current * (1 - decay * activation) + recovery * (base - current)));
      if (opt.trace) edges.push(Object.freeze({ source: edge.from, target: edge.to, base, current, activation, next }));
      return next;
    }));
    if (opt.trace) row.tickTrace = Object.freeze({ previous, raw, retained: row.verdict, edges: Object.freeze(edges) });
    return row;
  }

  readonly name: string;
  rules: RuleMeta[] = [];
  roles = new Map<string, string>();
  defeats: DefeatEdge[] = [];
  supersedes: SupersedeEdge[] = [];

  constructor(name: string) { this.name = name; }

  rule(fn: RuleFunc): Rule { return this._register(fn, Strength.Defeasible, "rule"); }
  counter(fn: RuleFunc): Rule { return this._register(fn, Strength.Defeasible, "counter"); }
  except(fn: RuleFunc): Rule { return this._register(fn, Strength.Defeater, "except"); }

  private _register(fn: RuleFunc, strength: Strength, role: string): Rule {
    if (typeof fn !== "function") {
      wiringErrors.set(this, new Error("expected rule function"));
      fn = () => [-1, null];
    }
    const id = ruleID(fn, []);
    const idx = this.rules.length;
    this.rules.push({ name: id, role, qualifier: 1.0, strength, defeats: [], specs: [], fn });
    this.roles.set(id, role);
    return new Rule(id, this, idx, fn);
  }

  evaluate(ctx: Context, option?: EvalOption): [verdict: number, evidence: unknown] {
    const result = this.claim(ctx, option);
    return [result.verdict, result.evidence];
  }

  evaluateTrace(ctx: Context, option?: EvalOption): [verdict: number, evidence: unknown, trace: TraceEntry[]] {
    const result = this.claim(ctx, { ...option, trace: true });
    return [result.verdict, result.evidence, result.trace!];
  }

  private claim(ctx: Context, option?: EvalOption): EvalResult {
    if (ctx == null) throw new Error("ctx must not be null");
    const { results } = this._evaluate(ctx, resolveOption(option), false);
    publishJudgment(ctx, this.name, results[0]);
    return results[0];
  }

  run(ctx: Context, option?: EvalOption): RunResult {
    if (ctx == null) throw new Error("ctx must not be null");
    const err = detectRunCycle(this);       // ★ 최상위 1회
    if (err) throw err;
    const opt = resolveOption(option);
    // Reject invalid child graphs before running any parent rule or handler.
    const graphs = new Set<Graph>([this]);
    for (const graph of graphs) {
      for (const rule of graph.rules) if (rule.runGraph) graphs.add(rule.runGraph);
      graph.plan(opt);
    }
    opt.trace = false;      // 강제 off — full pass는 공유·비초기화 상태에서만 정확
    opt.duration = false;
    return this._runDepth(ctx, opt, 0);
  }

  private _runDepth(ctx: Context, opt: Required<EvalOption>, depth: number): RunResult {
    if (depth > runMaxDepth) {
      throw new Error(`toulmin: run depth exceeded ${runMaxDepth} (possible runaway composition)`);
    }
    const st = this._evaluate(ctx, opt, true);   // full pass

    // full pass 상태(active/verdictCache/evidence)와 메타(specs/qualifier/role)로
    // 전 노드 TraceEntry[]를 등록 순서로 조립 (인덱스 i ↔ this.rules[i] 구조적 보장).
    const entries: TraceEntry[] = [];
    for (const r of this.rules) {
      entries.push({
        name: shortName(r.name),
        role: this.roles.get(r.name) ?? "rule",
        activated: st.active.get(r.name) ?? false,
        ruleVerdict: st.ruleVerdict.get(r.name) ?? -1.0,
        qualifier: r.qualifier,
        verdict: st.verdictCache.get(r.name) ?? 0,
        evidence: st.evidence.get(r.name),
        ground: ctx,
        specs: r.specs,
        excluded: st.excluded.has(r.name),
      });
    }

    const tr = createTrace(entries, ctx);

    for (let i = 0; i < entries.length; i++) {
      const meta = this.rules[i];          // 인덱스 대응
      // Active = activated && verdict > 0 인 노드만 발화/실행
      if (!(entries[i].activated && entries[i].verdict > 0)) continue;
      // (a) runOn 핸들러
      if (meta.runOn) {
        try {
          meta.runOn(entries[i], tr);
        } catch (e) {
          throw new Error(`runOn "${entries[i].name}": ${e}`);
        }
      }
      // (b) 실행 간선 — Active면 하위 그래프 Run (ctx 아래로, depth+1)
      if (meta.runGraph) {
        try {
          meta.runGraph._runDepth(ctx, opt, depth + 1);   // 같은 클래스 → private 접근 가능
        } catch (e) {
          throw new Error(`run "${entries[i].name}" → "${meta.runGraph.name}": ${e}`);
        }
      }
    }
    return { results: st.results, trace: tr };
  }

  private plan(opt: Required<EvalOption>) {
    const error = wiringErrors.get(this);
    if (error) throw error;
    // Build eval context
    const fnMap = new Map<string, RuleFunc>();
    const qualMap = new Map<string, number>();
    const strMap = new Map<string, Strength>();
    const specsMap = new Map<string, Specs>();
    const edges = new Map<string, string[]>();
    const forces = new Map<string, number[]>();   // forces[to][i] = force of edges[to][i]
    const roleMap = new Map(this.roles);

    for (const r of this.rules) {
      if (typeof r.fn !== "function" || !roleMap.has(r.name)) throw new Error("unresolved rule");
      fnMap.set(r.name, r.fn);
      qualMap.set(r.name, r.qualifier);
      strMap.set(r.name, r.strength);
      specsMap.set(r.name, r.specs);
    }
    if (fnMap.size !== this.rules.length) throw new Error("duplicate rule registration");
    for (const wires of [this.defeats, this.supersedes]) {
      const seen = new Set<string>();
      for (const { from, to } of wires) {
        if (!fnMap.has(from) || !fnMap.has(to)) throw new Error("unknown edge endpoint");
        const key = JSON.stringify([from, to]);
        if (seen.has(key)) throw new Error("duplicate edge " + key);
        seen.add(key);
      }
    }
    for (const d of this.defeats) {
      if (d.force !== undefined && !(Number.isFinite(d.force) && d.force >= 0 && d.force <= 1)) throw new Error("invalid attack force");
      const list = edges.get(d.to) ?? [];
      list.push(d.from);
      edges.set(d.to, list);
      const fl = forces.get(d.to) ?? [];
      fl.push(d.force ?? 1.0);
      forces.set(d.to, fl);
    }

    // Cycle detection
    const cycleErr = detectCycle(edges);
    if (cycleErr && opt.method !== EvalMethod.Recursive) throw cycleErr;
    const cycles = cycleErr ? cyclicComponents(fnMap.keys(), edges) : undefined;
    for (const id of cycles?.keys() ?? []) {
      if (strMap.get(id) === Strength.Defeater || roleMap.get(id) === "except") throw new Error(`toulmin: exception in defeat cycle at "${id}"`);
    }

    // Supersede edges: target → superseders. Never traversed; a cycle is an authoring error.
    const supersedeBy = new Map<string, string[]>();
    const supersedeAdj = new Map<string, string[]>();
    for (const s of this.supersedes) {
      supersedeBy.set(s.to, [...(supersedeBy.get(s.to) ?? []), s.from]);
      supersedeAdj.set(s.from, [...(supersedeAdj.get(s.from) ?? []), s.to]);
    }
    const supCycleErr = detectCycle(supersedeAdj);
    if (supCycleErr) throw new Error(`toulmin: supersede ${supCycleErr.message}`);

    // Build attacker set
    const attackerSet = new Set<string>();
    for (const attackers of edges.values()) {
      for (const a of attackers) attackerSet.add(a);
    }

    const claims = this.rules.filter(r => !attackerSet.has(r.name));
    if (claims.length !== 1 || roleMap.get(claims[0].name) !== "rule" || claims[0].strength === Strength.Defeater) {
      throw new Error("graph requires exactly one terminal general claim");
    }
    const reached = new Set([claims[0].name]);
    for (const id of reached) for (const a of edges.get(id) ?? []) reached.add(a);
    if (reached.size !== this.rules.length) throw new Error("cycle has no exit to claim");

    return { fnMap, qualMap, strMap, specsMap, edges, forces, roleMap, cycles, supersedeBy, attackerSet, claims };
  }

  private _evaluate(ctx: Context, opt: Required<EvalOption>, full: boolean, current?: number[]): {
    results: EvalResult[];
    active: Map<string, boolean>;
    ruleVerdict: Map<string, number>;
    verdictCache: Map<string, number>;
    evidence: Map<string, unknown>;
    excluded: Set<string>;
  } {
    const { fnMap, qualMap, strMap, specsMap, edges, forces, roleMap, cycles, supersedeBy, attackerSet, claims } = this.plan(opt);
    if (current) {
      const positions = new Map<string, number>();
      this.defeats.forEach(({ to }, i) => {
        const index = positions.get(to) ?? 0;
        forces.get(to)![index] = current[i];
        positions.set(to, index + 1);
      });
    }
    // Evaluation state
    const ran = new Set<string>();
    const active = new Map<string, boolean>();          // derived: ruleVerdict > -1
    const ruleVerdict = new Map<string, number>();      // rule function's own v in [-1, 1]
    const applicability = new Map<string, number>();    // a_eff
    const evidence = new Map<string, unknown>();
    const verdictCache = new Map<string, number>();
    let trace: TraceEntry[] = [];
    let err: Error | null = null;

    function inferRole(id: string): string {
      if (strMap.get(id) === Strength.Defeater) return "except";
      if (attackerSet.has(id)) return "counter";
      return "rule";
    }

    // Exceptions (except / Defeater) gate the target's applicability multiplicatively;
    // support edges always contribute to support, regardless of source role.
    function isExceptAttacker(id: string): boolean {
      return strMap.get(id) === Strength.Defeater || roleMap.get(id) === "except";
    }

    // Runs the rule function once; on error sets err and returns false.
    function runRule(id: string, fn: RuleFunc): boolean {
      const out = safeCall(fn, ctx, specsMap.get(id)!);   // every registered id has specs
      if (!out.ok) {
        err = new Error(`rule "${id}": ${out.error}`);
        return false;
      }
      ruleVerdict.set(id, out.verdict);
      active.set(id, out.verdict > -1.0);
      evidence.set(id, out.evidence);
      return true;
    }

    const supports = new Map<string, Set<string>>();
    for (const edge of this.defeats) {
      if (!edge.support || edge.force <= 0) continue;
      const sources = supports.get(edge.to) ?? new Set<string>();
      sources.add(edge.from);
      supports.set(edge.to, sources);
    }

    function equilibrium(id: string, evalFn: (source: string) => number): [number, number] {
      const base = ruleVerdict.get(id)!;
      let pro = 0, con = 0, gate = 1;
      if (strMap.get(id) !== Strength.Strict) {
        const fl = forces.get(id) ?? [];
        (edges.get(id) ?? []).forEach((source, i) => {
          const score = Math.max(0, evalFn(source));
          if (supports.get(id)?.has(source)) pro += fl[i] * score ** opt.n;
          else if (isExceptAttacker(source)) gate *= Math.max(0, 1 - fl[i] * score);
          else con += fl[i] * score ** opt.n;
        });
        if (base === -1) active.set(id, pro > 0);
      }
      const alpha = opt.alpha;
      const rate = alpha + pro + con;
      let v = (alpha / rate) * base + (pro - con) / rate;
      applicability.set(id, ((alpha / (alpha + pro)) * ((1 + base) / 2) + pro / (alpha + pro)) * gate);
      const q = qualMap.get(id)! * gate;
      if (q !== 1) v = q * (1 + v) - 1;
      return [Math.max(-1, Math.min(1, v)), rate];
    }

    function bind(id: string, traced: boolean): void {
      const fn = fnMap.get(id);
      if (!fn || ran.has(id)) return;
      ran.add(id);
      const start = traced && opt.duration ? performance.now() : 0;
      if (!runRule(id, fn) || !traced) return;
      trace.push({
        name: id,
        role: cycles ? roleMap.get(id) ?? inferRole(id) : inferRole(id),
        activated: active.get(id)!,
        ruleVerdict: ruleVerdict.get(id)!,
        qualifier: qualMap.get(id)!,
        verdict: 0,
        evidence: evidence.get(id),
        specs: specsMap.get(id),
        duration: opt.duration ? performance.now() - start : undefined,
        excluded: false,
      });
    }

    function calc(id: string, traced = false): number {
      if (err) return -1;
      const cached = verdictCache.get(id);
      if (cached !== undefined) return cached;
      const component = cycles?.get(id);
      if (component) return solve(component, id, traced);
      bind(id, traced);
      if (!active.get(id) && (!supports.has(id) || strMap.get(id) === Strength.Strict)) return -1;
      const [v] = equilibrium(id, aid => calc(aid, traced));
      verdictCache.set(id, v);
      return v;
    }

    function solve(component: string[], id: string, traced: boolean): number {
      // Freeze evidence and upstream scores before iterating the component.
      const previous = new Map<string, number>();
      for (const v of component) {
        bind(v, traced);
        if (err) throw err;
        previous.set(v, ruleVerdict.get(v)!);
      }
      const external = new Map<string, number>();
      for (const v of component) {
        if ((!active.get(v) && !supports.has(v)) || strMap.get(v) === Strength.Strict) continue;
        for (const a of edges.get(v) ?? []) {
          if (!previous.has(a)) external.set(a, calc(a, traced));
          if (err) throw err;
        }
      }
      const read = (a: string) => previous.get(a) ?? external.get(a)!;
      for (let round = 0; round < 4096; round++) {
        let delta = 0;
        for (const v of component) {
          if (!active.get(v) && (!supports.has(v) || strMap.get(v) === Strength.Strict)) {
            verdictCache.set(v, -1);
            continue;
          }
          const [target, rate] = equilibrium(v, read);
          const old = previous.get(v)!;
          verdictCache.set(v, old - Math.expm1(-rate) * (target - old));
          delta = Math.max(delta, Math.abs(target - old));
        }
        if (delta <= 1e-12) return verdictCache.get(id)!;
        for (const v of component) previous.set(v, verdictCache.get(v)!);
      }
      throw new Error(`toulmin: rebuttal cycle at "${id}" did not converge in 4096 rounds`);
    }

    // Reporting-only pass: a target is excluded when any superseder has a_eff > 0
    // (except gates count, rebuttals do not; a non-active superseder keeps a_eff 0).
    // Every superseder is calc'd (idempotent) — no short-circuit. An excluded
    // superseder keeps its power to exclude.
    function resolveSupersedes(): Set<string> {
      const excluded = new Set<string>();
      for (const [target, superseders] of supersedeBy) {
        let applicable = false;
        for (const from of superseders) {
          calc(from);
          if ((applicability.get(from) ?? 0) > 0) applicable = true;
        }
        if (applicable) excluded.add(target);
      }
      return excluded;
    }

    const results: EvalResult[] = [];
    const r = claims[0];
    const verdict = calc(r.name, opt.trace);
    if (err) throw err;
    if (!full || active.get(r.name)) {
      const result: EvalResult = {
        name: shortName(r.name),
        verdict,
        evidence: evidence.get(r.name),
        applicability: applicability.get(r.name) ?? 0,
      };
      if (opt.trace) {
        const excluded = resolveSupersedes();
        if (err) throw err;
        result.trace = trace.map(t => ({ ...t, activated: active.get(t.name)!, verdict: verdictCache.get(t.name) ?? t.verdict, name: shortName(t.name), excluded: excluded.has(t.name) }));
      }
      results.push(result);
    }

    if (full) {                                // run은 trace를 강제 off하므로 calc(non-trace)만 탐
      for (const r of this.rules) {
        if (!ran.has(r.name)) calc(r.name);    // 미도달 노드까지 평가
      }
      if (err) throw err;
    }

    const excluded = full ? resolveSupersedes() : new Set<string>();
    if (err) throw err;
    return { results, active, ruleVerdict, verdictCache, evidence, excluded };
  }
}

function resolveOption(opt?: EvalOption): Required<EvalOption> {
  const scale = (value: number | undefined): number => {
    if (value === undefined || value === 0) return 1;
    if (!Number.isFinite(value) || value < 0) throw new Error("toulmin: alpha and n must be finite and positive or zero for defaults");
    return value;
  };
  const resolved = {
    retention: opt?.retention ?? 0,
    alpha: scale(opt?.alpha),
    n: scale(opt?.n),
    method: opt?.method ?? EvalMethod.Matrix,
    trace: opt?.trace ?? false,
    duration: opt?.duration ?? false,
  };
  if (!Number.isFinite(resolved.retention) || resolved.retention < 0 || resolved.retention > 1) throw new Error('invalid retention');
  if (resolved.method !== EvalMethod.Matrix && resolved.method !== EvalMethod.Recursive) {
    throw new Error("toulmin: unsupported evaluation method");
  }
  if (resolved.duration) resolved.trace = true;
  return resolved;
}

// Tarjan's algorithm on target-to-attacker dependencies. Each member maps
// to the same array so component identity can be tested in constant time.
function cyclicComponents(ids: Iterable<string>, edges: Map<string, string[]>): Map<string, string[]> {
  const cycles = new Map<string, string[]>();
  const index = new Map<string, number>();
  const low = new Map<string, number>();
  const stack: string[] = [];
  const pending = new Set<string>();
  function visit(v: string): void {
    low.set(v, index.size);
    index.set(v, index.size);
    stack.push(v);
    pending.add(v);
    const attackers = edges.get(v) ?? [];
    for (const w of attackers) {
      if (!index.has(w)) {
        visit(w);
        low.set(v, Math.min(low.get(v)!, low.get(w)!));
      } else if (pending.has(w)) {
        low.set(v, Math.min(low.get(v)!, index.get(w)!));
      }
    }
    if (low.get(v) !== index.get(v)) return;
    const component: string[] = [];
    do {
      const w = stack.pop()!;
      pending.delete(w);
      component.push(w);
    } while (component.at(-1) !== v);
    if (component.length > 1 || attackers.includes(v)) {
      for (const id of component) cycles.set(id, component);
    }
  }
  for (const id of ids) if (!index.has(id)) visit(id);
  return cycles;
}

/** Advance claims against the prior snapshot, then stops against all new claims. */
export function tick(ctx: Context, graphs: Graph[], stops: Graph[], options: Record<string, EvalOption> = {}): Record<string, EvalResult> {
  if (!ctx || !graphs.length || !stops.length) throw new Error("tick requires context, claims and stop graphs");
  const old = ctx.get("judgments");
  if (old != null && !isPlainObject(old)) throw new Error("invalid tick judgments");
  const snapshot: Record<string, RecordRow> = Object.assign(Object.create(null), old);
  const names = new Set<string>();
  for (const graph of [...graphs, ...stops]) {
    if (!graph?.name || names.has(graph.name)) throw new Error("tick requires distinct named graphs");
    names.add(graph.name);
    snapshot[graph.name] ??= { verdict: 0, results: [] };
  }
  if (Object.keys(options).some(k => !names.has(k))) throw new Error("unknown tick graph");
  const pending: Record<string, EvalResult> = Object.create(null);
  function phase(group: Graph[]) {
    const results: Record<string, EvalResult> = Object.create(null);
    for (const g of group) {
      const values = new Map<string, unknown>();
      const local: Context = {
        get(key) {
          if (values.has(key)) return values.get(key);
          if (key !== "judgments") return ctx.get(key);
          return Object.fromEntries(Object.entries(snapshot).map(([name, r]) => [name, {
            verdict: r.verdict, results: r.results.map(row => ({ ...row, trace: row.trace?.map(t => ({ ...t })) })),
          }]));
        },
        set(key, value) { values.set(key, value); },
      };
      const opt = Object.hasOwn(options, g.name) ? options[g.name] : undefined;
      results[g.name] = pending[g.name] = g[evaluateTick](local, snapshot[g.name], resolveOption(opt));
    }
    return results;
  }
  for (const [name, row] of Object.entries(phase(graphs))) snapshot[name] = { verdict: row.verdict, results: [row] };
  const result = phase(stops);
  publishBatch(ctx, pending);
  return result;
}
