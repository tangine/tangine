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
  private quantifier = "";

  constructor(id: string, graph: Graph, idx: number, fn: RuleFunc) {
    this.id = id; this.graph = graph; this.idx = idx; this.fn = fn;
  }

  /**
   * Declares a defeat edge: this rule attacks target.
   * The optional force F in [0, 1] (default 1) scales the attack: a rebuttal
   * (counter or rule attacker) adds F·(v+1)/2 to the target's denominator, and an
   * exception (except) multiplies the target's applicability by 1 − F·(v+1)/2.
   * Throws if more than one force is given, or force is NaN or outside [0, 1].
   */
  attacks(target: Rule, ...force: number[]): void {
    const f = attackForce(force);
    this.graph.defeats.push({ from: this.id, to: target.id, force: f });
  }

  /**
   * Declares a supersede edge: while this rule's effective applicability
   * a_eff > 0 — its own (v+1)/2 after every except gate; counter rebuttals do
   * not count, strict rules keep a_eff = (v+1)/2 — target is crisply excluded
   * from the tally (TraceEntry.excluded). An exception that fully gates this
   * rule lifts the exclusion. The edge never enters the h-Categoriser traversal.
   */
  supersedes(target: Rule): void {
    this.graph.supersedes.push({ from: this.id, to: target.id });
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
    const role = this.graph.roles.get(oldID);
    if (role !== undefined) {
      this.graph.roles.delete(oldID);
      this.graph.roles.set(newID, role);
    }
    for (const edge of [...this.graph.defeats, ...this.graph.supersedes]) {
      if (edge.from === oldID) edge.from = newID;
      if (edge.to === oldID) edge.to = newID;
    }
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
    if (g == null) throw new Error("toulmin: run requires a non-null sub-graph");
    this.graph.rules[this.idx].runGraph = g;
    return this;
  }
}
