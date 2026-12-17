import { expect, it } from "vitest";
import { Graph, newContext, InSpec, OutSpec, CtxRef, arg, specsSet } from "../src/index.js";

it("publishes an ordered snapshot after successful evaluate and replaces only that graph", () => {
  const ctx = newContext(), graph = new Graph("approval");
  graph.rule(() => [.25, "first"]);
  const [v, evidence, trace] = graph.evaluateTrace(ctx);
  expect([v,evidence]).toEqual([.25,"first"]);
  const initial = ctx.get("judgments");
  ctx.set("judgments", null);
  expect(ctx.get("judgments")).toBe(initial);
  trace[0].name = "edited";
  expect(initial).toMatchObject({ approval: { verdict:v, results: [
    { verdict: v, evidence, trace: [{ name: expect.not.stringMatching(/^edited$/) }] },
  ] } });
  const failed = new Graph("approval");
  failed.rule(() => { throw new Error("failed rule"); });
  expect(() => failed.evaluate(ctx)).toThrow("failed rule");
  expect(ctx.get("judgments")).toBe(initial);
  for (const name of ["__proto__", "approval"]) {
    const inactive = new Graph(name);
    inactive.rule(()=>[-1,"inactive"]);
    expect(inactive.evaluate(ctx)).toEqual([-1,"inactive"]);
    expect(Object.getOwnPropertyDescriptor(ctx.get("judgments"), name)?.value).toMatchObject({
      verdict:-1, results:[{verdict:-1,evidence:"inactive"}],
    });
  }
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
  const earlier = new Graph("earlier"); earlier.rule(()=>[1,null]); earlier.evaluate(ctx);
  graph.evaluate(ctx);
  expect(seen).toEqual([.25, .75]);
  expect(ctx.get("judgments")).not.toHaveProperty("check");
  for (const path of [["judgments"], ["judgments", "batch"]]) {
    expect(() => specsSet([new OutSpec({ name: "x", path })], ctx, "x", null)).toThrow("read-only");
  }
});
