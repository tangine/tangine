import { expect, it } from "vitest";
import { Graph, newContext, tick, type EvalResult } from "../src/index.js";

type Records = Record<string, { verdict: number; results: EvalResult[] }>;
function claim(name: string, source: string, delta: number) {
  const graph = new Graph(name);
  graph.rule(c => [(c.get("judgments") as Records)[source].verdict + delta, name]);
  return graph;
}

it("advances claims then stops against two synchronous snapshots", () => {
  const a = claim("a", "b", .25), b = claim("b", "a", .5);
  const stops = [claim("stop", "a", 0), claim("other", "stop", 0)];
  for (const graphs of [[a, b], [b, a]]) {
    const ctx = newContext();
    for (const expected of [[.25, .5, .25, 0], [.75, .75, .75, .25]]) {
      const rows = tick(ctx, graphs, stops, { stop: { trace: true } });
      const records = ctx.get("judgments") as Records;
      expect([records.a.verdict, records.b.verdict, rows.stop.verdict, rows.other.verdict]).toEqual(expected);
      expect(rows.stop.trace).toHaveLength(1);
      expect(rows.stop.evidence).toBe("stop");
    }
  }
});

it.each([
  { base: .5, grow: false, recovery: .1, expected: [.5, .4, .33, .281] },
  { base: .5, grow: false, bound: .35, expected: [.5, .4, .35, .35] },
  { base: .5, grow: true, bound: .7, expected: [.5, .6, .7, .7] },
  { base: 1, grow: true, expected: [1, 1.2, 1.44, 1.728, 2, 2] },
  { base: 1, grow: true, bound: 1.3, expected: [1, 1.2, 1.3] },
])("compounds forces and retains prior verdicts $expected", ({base, grow, recovery, bound, expected}) => {
  const graph = new Graph("g");
  const root = graph.rule(() => [0, null]), source = graph.rule(() => [1, null]);
  source.supports(root, base);
  if (grow) source.strengthen(root, .2, 0, bound);
  else source.weaken(root, .2, recovery ?? 0, bound);
  for (const trace of [false, true]) {
    const ctx = newContext();
    let previous = 0;
    for (const force of expected) {
      tick(ctx, [graph], [claim("s", "g", 0)], { g: { trace, retention: .6 } });
      const row = (ctx.get("judgments") as Records).g.results[0];
      previous = .6 * previous + .4 * force / (1 + force);
      expect(row.verdict).toBeCloseTo(previous, 12);
      if (trace) expect(row.tickTrace!.edges[0].current).toBeCloseTo(force, 12);
    }
  }
  expect(graph.evaluate(newContext())[0]).toBeCloseTo(base / (1 + base), 12);
});

it("isolates failures and saturates a strengthened exception gate", () => {
  const graph = new Graph("g"), ctx = newContext();
  const root = graph.rule(c => [1, c.set("leak", 1)]);
  const gate = graph.except(() => [1, null]);
  gate.attacks(root);
  gate.strengthen(root, .2, 0);
  const stop = claim("s", "g", 0);
  expect(() => tick(ctx, [graph], [stop], { s: { retention: 1.2 } })).toThrow();
  expect(ctx.get("judgments")).toBeUndefined();
  expect(ctx.get("leak")).toBeUndefined();
  for (let i = 0; i < 2; i++) tick(ctx, [graph], [stop]);
  const row = (ctx.get("judgments") as Records).g.results[0];
  expect([row.verdict, row.applicability]).toEqual([-1, 0]);
});
