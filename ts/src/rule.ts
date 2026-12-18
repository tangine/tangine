import { wiringErrors } from "./rule-meta.js";
import type { Spec, NodeHandler } from "./types.js";
import type { Graph } from "./graph.js";
import { MapContext } from "./map-context.js";
import { safeCall } from "./safe-call.js";
import type { EvalResult, Context, RuleFunc } from "./types.js";
import { ruleID } from "./rule-id.js";
import { attackForce } from "./attack-force.js";

// Keep explicit undefined bindings local and judgment publication engine-only.
class ItemContext extends MapContext {
  private readonly keys = new Set<string>();
  constructor(private readonly parent: Context) { super(); }

  override get(key: string): unknown {
    const value = super.get(key);
    return value !== undefined || this.keys.has(key) ? value : this.parent.get(key);
  }

  override set(key: string, value: unknown): void {
    if (key === "judgments") return;
    this.keys.add(key);
    super.set(key, value);
  }
}

export class Rule {
  id: string;
  private graph: Graph;
  private idx: number;
  private fn: RuleFunc;
  private readonly role: string;
  private quantifier = "";

  constructor(id: string, graph: Graph, idx: number, fn: RuleFunc) {
    this.role = graph.roles.get(id)!;
    this.id = id; this.graph = graph; this.idx = idx; this.fn = fn;
  }

  /**
   * Contribute positive verdicts to the target's attack or exception gate.
   */
  attacks(target: Rule, ...force: number[]): void {
    this.connect(target, false, force);
  }

  supports(target: Rule, ...force: number[]): void {
    this.connect(target, true, force);
  }

  weaken(target: Rule, decay: number, recovery: number, floor = 0): void {
    this.setRates(target, decay, recovery, floor, 1, false);
  }

  strengthen(target: Rule, growth: number, recovery: number, ceiling = 2): void {
    this.setRates(target, growth, recovery, 0, ceiling, true);
  }

  private setRates(target: Rule, rate: number, recovery: number, floor: number, ceiling: number, grow: boolean): void {
    const edge = this.graph.defeats.slice().reverse().find(e => e.from === this.id && e.to === target?.id);
    if (!edge || target.graph !== this.graph || edge.rates ||
        !Number.isFinite(ceiling) || ceiling > 2 || ![rate, recovery, floor].every(x => Number.isFinite(x) && x >= 0 && x <= 1) ||
        floor > edge.force || ceiling < edge.force) {
      wiringErrors.set(this.graph, new Error("invalid tick rates, edge or bounds"));
      return;
    }
    edge.rates = { decay: grow ? -rate : rate, recovery, floor, ceiling };
  }

  private connect(target: Rule, support: boolean, force: number[]): void {
    if (target?.graph !== this.graph) {
      wiringErrors.set(this.graph, new Error("attack target must belong to same graph"));
      return;
    }
    let f: number;
    try { f = attackForce(force); }
    catch (err) { wiringErrors.set(this.graph, err as Error); return; }
    const source = this;
    this.graph.defeats.push({ get from() { return source.id; }, get to() { return target.id; }, force: f, support });
  }

  /**
   * Declares a supersede edge: while this rule's effective applicability
   * a_eff > 0 — its supported applicability after every except gate; counter rebuttals do
   * not count, strict rules keep a_eff = (v+1)/2 — target is crisply excluded
   * from the tally (TraceEntry.excluded). An exception that fully gates this
   * rule lifts the exclusion. The edge never enters the shunting traversal.
   */
  supersedes(target: Rule): void {
    if (target?.graph !== this.graph) {
      wiringErrors.set(this.graph, new Error("supersede target must belong to same graph"));
      return;
    }
    const source = this;
    this.graph.supersedes.push({ get from() { return source.id; }, get to() { return target.id; } });
  }

  with(spec: Spec): Rule {
    spec.validate();
    const meta = this.graph.rules[this.idx];
    meta.specs.push(spec);
    return this.refreshID();
  }

  /** Evaluate each element in a child scope and take the minimum (empty = +1). */
  all(list: string, item: string): Rule {
    return this.quantify("All", list, item);
  }

  /** Evaluate each element in a child scope and take the maximum (empty = -1). */
  any(list: string, item: string): Rule {
    return this.quantify("Any", list, item);
  }

  private quantify(mode: "All" | "Any", list: string, item: string): Rule {
    if (!list || !item || this.quantifier) {
      throw new Error("expected one quantifier with nonempty list and item names");
    }
    this.quantifier = "#" + mode + "(" + JSON.stringify(list) + "," + JSON.stringify(item) + ")";
    const meta = this.graph.rules[this.idx];
    const fn = meta.fn;
    meta.fn = (parent, specs) => {
      const xs = parent.get(list);
      if (!Array.isArray(xs)) throw new Error(mode + ": " + JSON.stringify(list) + " must be an array");
      const evidence: EvalResult[] = [];
      let verdict = mode === "All" ? 1 : -1;
      // Even a decisive score must not hide later evidence or errors.
      for (let i = 0; i < xs.length; i++) {
        const child = new ItemContext(parent);
        child.set(item, xs[i]);
        const name = list + "[" + i + "]";
        const r = safeCall(fn, child, specs);
        if (!r.ok) throw new Error(name + ": " + r.error);
        evidence.push({ name, verdict: r.verdict, applicability: (r.verdict + 1) / 2, evidence: r.evidence });
        verdict = mode === "All" ? Math.min(verdict, r.verdict) : Math.max(verdict, r.verdict);
      }
      return [verdict, evidence];
    };
    return this.refreshID();
  }

  private refreshID(): Rule {
    const meta = this.graph.rules[this.idx];
    const oldID = meta.name;
    const newID = ruleID(this.fn, meta.specs) + this.quantifier;
    meta.name = newID;
    this.id = newID;
    const other = this.graph.rules.find(r => r.name === oldID);
    if (other) this.graph.roles.set(oldID, other.role);
    else this.graph.roles.delete(oldID);
    this.graph.roles.set(newID, this.role);
    return this;
  }

  qualifier(q: number): Rule {
    if (Number.isNaN(q) || q < 0.0 || q > 1.0) throw new Error("qualifier must be between 0.0 and 1.0");
    this.graph.rules[this.idx].qualifier = q;
    return this;
  }

  runOn(h: NodeHandler): Rule {
    this.graph.rules[this.idx].runOn = h;
    return this;
  }

  run(g: Graph): Rule {
    if (g == null) {
      wiringErrors.set(this.graph, new Error("toulmin: run requires a non-null sub-graph"));
      return this;
    }
    this.graph.rules[this.idx].runGraph = g;
    return this;
  }
}
