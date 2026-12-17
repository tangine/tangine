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
      expect(entries.find(t => t.name.startsWith("A"))!.verdict).toBeCloseTo(.6568494870400758, 11);
      expect(entries.find(t => t.name.startsWith("B"))!.verdict).toBeCloseTo(.0603911498607137, 11);
    }
    expect(v).toBeCloseTo(2/(1+.5*((1+.6568494870400758)/2)**2/1.5)-1,11);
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
    expect(() => g.run(newContext(), { ...recursive, n: 5 })).toThrow(/did not converge/);
    expect([calls, fired]).toEqual([1, 0]);
    const r = g.run(newContext(), recursive);
    expect(r.trace.all()[0].verdict).toBeCloseTo(Math.sqrt(5) - 2, 11);
    expect([calls, fired]).toEqual([2, 1]);
  });

  it("preserves DAG defaults and limits alpha and n to rebuttals", () => {
    const g = new Graph("dag");
    const a = g.rule(A);
    g.counter(E).attacks(a, .5);
    g.except(B).attacks(a, .25);
    for (const method of [EvalMethod.Matrix, EvalMethod.Recursive]) {
      const r = g.evaluate(newContext(), { method, alpha: 2, n: 2 });
      expect(r[0]).toBeCloseTo(1.65 / 1.0625 - 1, 12);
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
