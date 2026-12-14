import { expect, it } from "vitest";
import { Graph, newContext, InSpec, OutSpec, CtxRef, arg, specsSet } from "../src/index.js";

it("publishes an ordered snapshot after successful evaluate and replaces only that graph", () => {
  const ctx = newContext(), graph = new Graph("approval");
  graph.rule(() => [.25, "first"]);
  graph.rule(() => [-1, "inactive"]);
  graph.rule(() => [.75, "second"]);
  const results = graph.evaluate(ctx, { trace: true });
  const initial = ctx.get("judgments");
  expect(initial).toEqual({ approval: {
    verdict: .75,
    results: results,
  } });
  expect(results.map(r => r.evidence)).toEqual(["first", "second"]);
  ctx.set("judgments", null);
  expect(ctx.get("judgments")).toBe(initial);
  results[0].verdict = -1;
  results[0].trace![0].name = "edited";
  expect(initial).toMatchObject({ approval: { results: [
    { verdict: .25, trace: [{ name: expect.not.stringMatching(/^edited$/) }] },
    { verdict: .75 },
  ] } });
  const failed = new Graph("approval");
  failed.rule(() => { throw new Error("failed rule"); });
  expect(() => failed.evaluate(ctx)).toThrow("failed rule");
  expect(ctx.get("judgments")).toBe(initial);
  new Graph("__proto__").evaluate(ctx);
  expect(Object.getOwnPropertyDescriptor(ctx.get("judgments"), "__proto__")?.value.verdict).toBe(-1);
  new Graph("approval").evaluate(ctx);
  expect(ctx.get("judgments")).toEqual({
    ["__proto__"]: { verdict: -1, results: [] }, approval: { verdict: -1, results: [] },
  });
});

it("isolates each quantified evaluation and permits reads via CtxRef only", () => {
  const ctx = newContext(), graph = new Graph("batch"), child = new Graph("check");
  child.rule(c => [c.get("score") as number, "child"]);
  ctx.set("scores", [.25, .75]);
  const seen: unknown[] = [];
  const field = new InSpec({ name: "v", value: new CtxRef(["judgments", "check", "verdict"]) });
  graph.rule(c => {
    const inherited = c.get("judgments");
    c.set("judgments", { forged: true });
    expect(c.get("judgments")).toBe(inherited);
    child.evaluate(c);
    const current = c.get("judgments");
    c.set("judgments", null);
    expect(c.get("judgments")).toBe(current);
    seen.push(arg(c, [field], "v"));
    return [1, null];
  }).all("scores", "score");
  new Graph("earlier").evaluate(ctx);
  graph.evaluate(ctx);
  expect(seen).toEqual([.25, .75]);
  expect(ctx.get("judgments")).not.toHaveProperty("check");
  for (const path of [["judgments"], ["judgments", "batch"]]) {
    expect(() => specsSet([new OutSpec({ name: "x", path })], ctx, "x", null)).toThrow("read-only");
  }
});
