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
    const result = g.evaluate(newContext(), opt);
    const run = g.run(newContext(), opt);
    for (const r of [result, run.results]) {
      expect(r).toHaveLength(2);
      expect(r[0].verdict).toBeCloseTo(.6568494870400758, 11);
      expect(r[1].verdict).toBeCloseTo(.0603911498607137, 11);
      expect(r.map(x => x.applicability)).toEqual([.875, .7]);
    }
    expect(result[0].trace).toHaveLength(3);
    expect(result[0].trace!.find(t => t.name === result[0].name)!.verdict).toBe(result[0].verdict);
    expect(run.trace.all()).toHaveLength(3);
    expect(() => g.run(newContext())).toThrow(/cycle/);
    const C: RuleFunc = () => [1, null];
    a.attacks(g.rule(C), .5);
    const r = g.evaluate(newContext(), opt);
    expect(r).toHaveLength(1);
    expect(r[0].verdict).toBeCloseTo(2 / (1 + .5 * ((1 + result[0].verdict) / 2) ** 2 / 1.5) - 1, 11);
  });

  it("dispatches only after convergence and binds evidence once", () => {
    const g = new Graph("self");
    let calls = 0, fired = 0;
    const self: RuleFunc = () => { calls++; return [1, null]; };
    const a = g.rule(self).runOn(() => { fired++; });
    a.attacks(a);
    expect(() => g.run(newContext(), { ...recursive, n: 5 })).toThrow(/did not converge/);
    expect([calls, fired]).toEqual([1, 0]);
    const r = g.run(newContext(), recursive);
    expect(r.results[0].verdict).toBeCloseTo(Math.sqrt(5) - 2, 11);
    expect([calls, fired]).toEqual([2, 1]);
  });

  it("preserves DAG defaults and limits alpha and n to rebuttals", () => {
    const g = new Graph("dag");
    const a = g.rule(A);
    g.counter(E).attacks(a, .5);
    g.except(B).attacks(a, .25);
    for (const method of [EvalMethod.Matrix, EvalMethod.Recursive]) {
      const r = g.evaluate(newContext(), { method, alpha: 2, n: 2 });
      expect(r[0].verdict).toBeCloseTo(1.65 / 1.0625 - 1, 12);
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
