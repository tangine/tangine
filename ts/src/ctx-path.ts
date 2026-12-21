import type { Context } from "./types.js";
import { CtxRef } from "./ctx-ref.js";

/** True for a plain object ({} literal, JSON object): the TS form of map[string]any. */
export function isPlainObject(v: unknown): v is Record<string, unknown> {
  if (v === null || typeof v !== "object" || Array.isArray(v)) return false;
  const proto = Object.getPrototypeOf(v);
  return proto === Object.prototype || proto === null;
}

/**
 * stepInto returns cur[step] for a plain object (exact own key), or the
 * property step of a class instance — exact name first, then case-insensitive
 * (Go: map key or exported struct field). Anything else is absent.
 */
export function stepInto(cur: unknown, step: string): [unknown, boolean] {
  if (isPlainObject(cur)) {
    return Object.hasOwn(cur, step) ? [cur[step], true] : [undefined, false];
  }
  if (cur === null || typeof cur !== "object" || Array.isArray(cur)) return [undefined, false];
  const obj = cur as Record<string, unknown>;
  if (step in obj && typeof obj[step] !== "function") return [obj[step], true];
  const lower = step.toLowerCase();
  for (const k of Object.keys(obj)) {
    if (k.toLowerCase() === lower) return [obj[k], true];
  }
  return [undefined, false];
}

/** ctxGet reads key from ctx; undefined means absent. */
function ctxGet(ctx: Context, key: string): [unknown, boolean] {
  const v = ctx.get(key);
  return v === undefined ? [undefined, false] : [v, true];
}

/** readPath reads ctx[a] or ctx[a][b] (see stepInto). */
export function readPath(ctx: Context, path: string[]): [unknown, boolean] {
  const [v, ok] = ctxGet(ctx, path[0]);
  if (!ok || path.length === 1) return [v, ok];
  return stepInto(v, path[1]);
}

/** readRef returns the value at path in ctx, walking every step after the first with stepInto. */
export function readRef(ctx: Context, path: string[]): [unknown, boolean] {
  if (path.length === 0) return [undefined, false];
  let [v, ok] = ctxGet(ctx, path[0]);
  for (const step of path.slice(1)) {
    if (!ok) return [undefined, false];
    [v, ok] = stepInto(v, step);
  }
  return ok ? [v, true] : [undefined, false];
}

/**
 * writePath sets ctx[path[0]] = v, or for two steps replaces ctx[a] with a
 * copy of its plain object that has b = v (a new object when a is absent or
 * null). Any other value at a is an error. path must already be validated.
 */
export function writePath(ctx: Context, path: string[], v: unknown): void {
  if (path.length === 1) {
    ctx.set(path[0], v);
    return;
  }
  const cur = ctx.get(path[0]);
  if (cur === undefined || cur === null) {
    ctx.set(path[0], { [path[1]]: v });
    return;
  }
  if (isPlainObject(cur)) {
    ctx.set(path[0], { ...cur, [path[1]]: v });
    return;
  }
  throw new Error(`tangine: cannot write ${path[0]}[${JSON.stringify(path[1])}]: ctx[${JSON.stringify(path[0])}] is ${goTypeName(cur)}, not map[string]any`);
}

/** validatePath checks that path has 1 or 2 steps, none empty. */
export function validatePath(kind: string, name: string, path: string[] | undefined): void {
  const n = path?.length ?? 0;
  if (n < 1 || n > 2) {
    throw new Error(`${kind} spec ${JSON.stringify(name)}: path must have 1 or 2 steps, got ${n}`);
  }
  for (const step of path!) {
    if (step === "") throw new Error(`${kind} spec ${JSON.stringify(name)}: empty path step`);
  }
}

/**
 * resolveRefs returns v with each CtxRef (at the top, or nested in plain
 * objects and arrays) replaced by its value in ctx. An absent reference
 * becomes null and its path ("a.b") is appended to missing. Objects and arrays
 * that contain a reference are copied; v itself is never modified, and
 * changed reports whether anything was replaced.
 */
export function resolveRefs(ctx: Context, v: unknown, missing: string[]): [unknown, boolean] {
  if (v instanceof CtxRef) {
    const [r, ok] = readRef(ctx, v.path);
    if (!ok) {
      missing.push(v.path.join("."));
      return [null, true];
    }
    return [r, true];
  }
  if (Array.isArray(v)) {
    let out: unknown[] | undefined;
    v.forEach((e, i) => {
      const [r, changed] = resolveRefs(ctx, e, missing);
      if (changed && !out) out = [...v];
      if (out) out[i] = r;
    });
    return out ? [out, true] : [v, false];
  }
  if (isPlainObject(v)) {
    let out: Record<string, unknown> | undefined;
    for (const [k, e] of Object.entries(v)) {
      const [r, changed] = resolveRefs(ctx, e, missing);
      if (changed) {
        if (!out) out = { ...v };
        out[k] = r;
      }
    }
    return out ? [out, true] : [v, false];
  }
  return [v, false];
}

/**
 * goTypeName names a value's type the way Go's %T would for the value it
 * stands for: string, int64 (integer number or bigint), float64, bool,
 * []any, []byte, map[string]any, time.Time, <nil>, or the class name.
 */
export function goTypeName(v: unknown): string {
  if (v === null || v === undefined) return "<nil>";
  switch (typeof v) {
    case "string": return "string";
    case "boolean": return "bool";
    case "bigint": return "int64";
    case "number": return Number.isInteger(v) ? "int64" : "float64";
    case "function": return "func";
  }
  if (Array.isArray(v)) return "[]any";
  if (v instanceof Uint8Array) return "[]byte";
  if (v instanceof Date) return "time.Time";
  if (isPlainObject(v)) return "map[string]any";
  return (v as object).constructor?.name ?? "object";
}
