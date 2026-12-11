import type { Context, Specs } from "./types.js";
import { InSpec } from "./in-spec.js";
import { OutSpec } from "./out-spec.js";
import { goTypeName, writePath } from "./ctx-path.js";

/**
 * TypeCheck stands in for Go's type parameter T of Arg[T] / OptArg[T]:
 * name is the Go type name used in errors ("string", "int64", ...), is the
 * runtime check.
 */
export interface TypeCheck<T> {
  name: string;
  is(v: unknown): v is T;
}

/** specsInput returns the InSpec named name (an OutSpec of the same name does not count). */
export function specsInput(specs: Specs, name: string): InSpec | undefined {
  for (const sp of specs) {
    if (sp instanceof InSpec && sp.name === name) return sp;
  }
  return undefined;
}

/**
 * specsGet (Go Specs.Get) returns the input named name: read from ctx (1–2
 * steps) when its InSpec has a path, otherwise the literal value with every
 * CtxRef inside it resolved against ctx now. ok is false when no InSpec has
 * that name, its ctx path is absent, or its value is a CtxRef whose path is
 * absent. A nested CtxRef whose path is absent is null in the result and ok
 * stays true; a null value is returned with ok true.
 */
export function specsGet(specs: Specs, ctx: Context, name: string): [unknown, boolean] {
  const input = specsInput(specs, name);
  if (!input) return [undefined, false];
  const r = input.resolve(ctx);
  return [r.value, r.ok];
}

/**
 * specsSet (Go Specs.Set) writes v to the ctx path of the OutSpec named
 * name. When the caller declared no such output it does nothing. Throws when
 * the OutSpec is invalid or the 2-step write target is not a plain object.
 */
export function specsSet(specs: Specs, ctx: Context, name: string, v: unknown): void {
  for (const sp of specs) {
    if (!(sp instanceof OutSpec) || sp.name !== name) continue;
    sp.validate();
    writePath(ctx, sp.path, v);
    return;
  }
}

/** castArg checks v against want; null gives null (the zero value), any other mismatch throws. */
export function castArg<T>(name: string, v: unknown, want?: TypeCheck<T>): T {
  if (v === null || v === undefined) return null as T;
  if (want && !want.is(v)) {
    throw new Error(`toulmin: input ${JSON.stringify(name)}: want ${want.name}, got ${goTypeName(v)}`);
  }
  return v as T;
}

/**
 * arg (Go Arg[T]) reads the required input name as T. It throws when no
 * InSpec has that name or its ctx path is absent ("missing"), when a CtxRef in
 * its value, at any depth, does not resolve ("unresolved ref <path>"), when
 * the value is null ("nil value"), or when want is given and rejects it.
 */
export function arg<T = unknown>(ctx: Context, specs: Specs, name: string, want?: TypeCheck<T>): T {
  const input = specsInput(specs, name);
  if (!input) throw new Error(`toulmin: missing input ${JSON.stringify(name)}`);
  const { value, ok, missing } = input.resolve(ctx);
  if (missing.length > 0) {
    missing.sort();
    throw new Error(`toulmin: input ${JSON.stringify(name)}: unresolved ref ${missing.join(", ")}`);
  }
  if (!ok) {
    throw new Error(`toulmin: missing input ${JSON.stringify(name)}: path ${(input.path ?? []).join(".")} absent`);
  }
  if (value === null || value === undefined) {
    throw new Error(`toulmin: input ${JSON.stringify(name)}: nil value`);
  }
  return castArg(name, value, want);
}

/**
 * optArg (Go OptArg[T]) is arg for optional inputs: an input that is
 * missing, whose ctx path (or top-level CtxRef) is absent, or whose value is
 * null yields null (Go: T's zero value) and no error. A value of another type
 * still throws.
 */
export function optArg<T = unknown>(ctx: Context, specs: Specs, name: string, want?: TypeCheck<T>): T | null {
  const [v, ok] = specsGet(specs, ctx, name);
  if (!ok) return null;
  return castArg(name, v, want);
}
