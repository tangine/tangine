import { expect, test } from "vitest";
import { Graph, InSpec, newContext, type RuleFunc } from "../src/index.js";

test("quantifiers read parents and isolate writes, retaining every score", () => {
  const ctx = newContext();
  ctx.set("factor", 1);
  ctx.set("x", 99);
  const score: RuleFunc = c => {
    const x = c.get("x") as number;
    const f = c.get("factor") as number;
    c.set("factor", 0);
    return [x * f, x];
  };
  const g = new Graph("q");
  g.rule(score).all("xs", "x");
  const any = new Graph("any");
  any.rule(score).any("xs", "x");
  ctx.set("xs", [.25, .75]);
  const results = g.evaluate(ctx, { trace: true });
  expect([results[0], any.evaluate(ctx)[0]]).toEqual([.25, .75]);
  expect(results[1]).toEqual([
    { name: "xs[0]", verdict: .25, applicability: .625, evidence: .25 },
    { name: "xs[1]", verdict: .75, applicability: .875, evidence: .75 },
  ]);
  expect(ctx.get("factor")).toBe(1);
  expect(ctx.get("x")).toBe(99);
  ctx.set("xs", []);
  expect(g.evaluate(ctx)[0]).toBe(1);
  expect(any.evaluate(ctx)[0]).toBe(-1);
  ctx.set("xs", [-1, 2]);
  expect(() => g.evaluate(ctx)).toThrow(/xs\[1\]/);
  ctx.set("xs", false);
  expect(() => g.evaluate(ctx)).toThrow(/array/);
});

test("edges and role survive quantification and subsequent bindings", () => {
  const g = new Graph("q");
  const a = g.rule(() => [1, null]);
  const b = g.except(ctx => [ctx.get("x") as boolean, null]);
  b.attacks(a);
  b.any("items", "x").with(new InSpec({ name: "n", value: 1 }));
  expect(g.defeats[0].from).toBe(b.id);
  expect(g.roles.get(b.id)).toBe("except");
  expect(b.id).toContain('#Any("items","x")');
  const ctx = newContext();
  ctx.set("items", [false, true]);
  expect(g.evaluate(ctx)[0]).toBe(-1);
  expect(() => b.all("items", "item")).toThrow(/quantifier/);
  expect(() => a.any("", "item")).toThrow(/quantifier/);
});
