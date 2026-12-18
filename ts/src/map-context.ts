import type { Context, EvalResult } from "./types.js";
import { isPlainObject } from "./ctx-path.js";

// Graph output is separate from the host's writable inputs.
const judgments = new WeakMap<MapContext, object>();

export class MapContext implements Context {
  private data = new Map<string, unknown>();
  get(key: string): unknown {
    return key === "judgments" ? judgments.get(this) : this.data.get(key);
  }
  set(key: string, value: unknown): void {
    if (key !== "judgments") this.data.set(key, value);
  }
}
export function newContext(): MapContext { return new MapContext(); }

/** Engine-internal publication. Not exported by the package entry point. */
export function publishJudgment(ctx: Context, name: string, result: EvalResult): void {
  // A quantified child may see the parent's judgments. Publish a fresh
  // index locally only after evaluation succeeds, never mutate an inherited one.
  publishBatch(ctx, { [name]: result });
}

function record(result: EvalResult) {
  const { verdict, trace, ...rest } = result;
  const detail = Object.freeze({ verdict, ...rest, ...(trace ? {
    trace: Object.freeze(trace.map(item => Object.freeze({ ...item }))),
  } : {}) });
  return Object.freeze({ verdict, results: Object.freeze([detail]) });
}

export function publishBatch(ctx: Context, results: Record<string, EvalResult>): void {
  const previous = ctx.get("judgments");
  const batch = Object.fromEntries(Object.entries(results).map(([name, row]) => [name, record(row)]));
  const records = Object.freeze({ ...(isPlainObject(previous) ? previous : {}), ...batch });
  if (ctx instanceof MapContext) judgments.set(ctx, records);
  else ctx.set("judgments", records);
}
