import { describe, it, expect } from "vitest";
import { EvalMethod, Graph, newContext, type RuleFunc } from "../src/index.js";

const recursive = { method: EvalMethod.Recursive };
const A: RuleFunc = () => [1, null];
const B: RuleFunc = () => [.4, null];
const E: RuleFunc = () => [0, null];

describe("recursive rebuttals", () => {
  it("matches Go for asymmetric attacks with an external gate", () => {
    const g = new Graph("parity");
    const a = g.rule(A), b = g.rule(B);
    a.attacks(b, .7);
    b.attacks(a, .3);
    g.except(E).attacks(a, .25);
    expect(() => g.evaluate(newContext())).toThrow(/cycle/);
    const opt = { ...recursive, alpha: 1.5, n: 2, trace: true };
    expect(() => g.evaluate(newContext(), opt)).toThrow(/claim/);
    a.attacks(g.rule(() => [1, "road"]), .5);
    const [v, evidence, trace] = g.evaluateTrace(newContext(), opt);
    expect(evidence).toBe("road");
    const run = g.run(newContext(), opt);
    for (const entries of [trace, run.trace.all()]) {
      expect(entries).toHaveLength(4);
      expect(entries.find(t => t.name.startsWith("A"))!.verdict).toBeCloseTo(1, 11);
      expect(entries.find(t => t.name.startsWith("B"))!.verdict).toBeCloseTo(-.1 / 2.2, 11);
    }
    expect(v).toBeCloseTo(2/(1+.5*((1+1)/2)**2/1.5)-1,11);
    expect(run.results[0].verdict).toBe(v);
    expect(() => g.run(newContext())).toThrow(/cycle/);
  });

  it("dispatches only after convergence and binds evidence once", () => {
    const g = new Graph("self");
    let calls = 0, fired = 0;
    const self: RuleFunc = () => { calls++; return [1, null]; };
    const a = g.rule(self).runOn(() => { fired++; });
    a.attacks(a);
    a.attacks(g.rule(A));
    expect(() => g.run(newContext(), { ...recursive, n: 100 })).toThrow(/did not converge/);
    expect([calls, fired]).toEqual([1, 0]);
    const r = g.run(newContext(), recursive);
    expect(r.trace.all()[0].verdict).toBeCloseTo(Math.sqrt(2) - 1, 11);
    expect([calls, fired]).toEqual([2, 1]);
  });

  it("preserves DAG defaults and limits alpha and n to rebuttals", () => {
    const g = new Graph("dag");
    const a = g.rule(A);
    g.counter(E).attacks(a, .5);
    g.except(B).attacks(a, .25);
    for (const method of [EvalMethod.Matrix, EvalMethod.Recursive]) {
      const r = g.evaluate(newContext(), { method, alpha: 2, n: 2 });
      expect(r[0]).toBeCloseTo(.8, 12);
      expect(g.evaluate(newContext(), { method, alpha: 0, n: 0 })).toEqual(g.evaluate(newContext()));
    }
    for (const x of [-1, NaN, Infinity]) {
      expect(() => g.evaluate(newContext(), { alpha: x })).toThrow();
      expect(() => g.run(newContext(), { n: x })).toThrow();
    }
  });

  it("rejects exception, priority and execution cycles", () => {
    const g = new Graph("except");
    const a = g.rule(A), e = g.except(E);
    a.attacks(e);
    e.attacks(a);
    expect(() => g.evaluate(newContext(), recursive)).toThrow(/exception/);
    const p = new Graph("priority");
    const b = p.rule(A), c = p.rule(B);
    b.supersedes(c);
    c.supersedes(b);
    expect(() => p.evaluate(newContext(), recursive)).toThrow(/supersede cycle/);
    const s = new Graph("dispatch");
    s.rule(A).run(s);
    expect(() => s.run(newContext(), recursive)).toThrow(/run cycle/);
  });
});

describe("support", () => {
  it.each([
    [-1, 1, 0, 1, 1, 0], [-.5, 1, 0, 1, 1, .25],
    [0, 1, 1, 1, 1, 0], [.5, -.3, -.1, 1, .5, .5],
    [0, .5, 1, 2, 2, -.75 / 3.25], [0, 1, 0, Number.MIN_VALUE, 1, 1],
  ])("combines base %d, support %d and attack %d", (base, pro, con, alpha, n, want) => {
    const g = new Graph("support");
    const target = g.rule(() => [base, "claim"]);
    g.rule(() => [pro, "pro"]).supports(target);
    g.counter(() => [con, "con"]).attacks(target);
    for (const method of [EvalMethod.Matrix, EvalMethod.Recursive]) {
      const opt = { method, alpha, n };
      const [v, evidence, trace] = g.evaluateTrace(newContext(), opt);
      expect(v).toBeCloseTo(want, 12);
      expect(evidence).toBe("claim");
      expect(trace).toHaveLength(3);
      expect(trace.find(t => t.evidence === "claim")!.activated).toBe(true);
      expect(g.run(newContext(), opt).results[0].verdict).toBe(v);
    }
  });

  it.each([false, true])("solves feedback once per source, mixed=%s", mixed => {
    let calls = 0;
    const g = new Graph("feedback");
    const a = g.rule(() => { calls++; return [.5, "a"]; });
    const b = g.rule(() => { calls++; return [.4, "b"]; });
    a.supports(b, .5);
    b.supports(g.rule(() => [0, "claim"]));
    if (mixed) b.attacks(a, .25);
    else b.supports(a, .25);
    expect(() => g.evaluate(newContext())).toThrow(/cycle/);
    expect(calls).toBe(0);
    const [v, , trace] = g.evaluateTrace(newContext(), recursive);
    expect(calls).toBe(2);
    const x = trace.find(t => t.evidence === "a")!.verdict;
    const y = trace.find(t => t.evidence === "b")!.verdict;
    expect(x * (1 + .25*y)).toBeCloseTo(.5 + (mixed ? -.25 : .25)*y, 11);
    expect(y * (1 + .5*x)).toBeCloseTo(.4 + .5*x, 11);
    expect(v).toBeCloseTo(y / (1 + y), 11);
  });

  it("validates force and duplicate supports and skips silent support", () => {
    for (const force of [[-1], [2], [NaN], [1, 1], []]) {
      const g = new Graph("silent");
      const target = g.rule(() => [-1, null]);
      const source = g.rule(E);
      source.supports(target, ...force);
      if (!force.length) {
        expect(g.run(newContext()).results).toHaveLength(0);
        source.supports(target);
      }
      expect(() => g.evaluate(newContext())).toThrow();
    }
  });
});

it("keeps inactive targets lazy with zero-force support", () => {
  let calls = 0;
  const g = new Graph("inactive");
  const target = g.rule(() => [-1, null]);
  g.rule(() => { calls++; return [1, null]; }).supports(target, 0);
  for (const method of [EvalMethod.Matrix, EvalMethod.Recursive]) {
    const [v, , trace] = g.evaluateTrace(newContext(), { method });
    expect(v).toBe(-1);
    expect(trace).toHaveLength(1);
    expect(calls).toBe(0);
  }
});
