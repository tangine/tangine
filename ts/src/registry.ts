import { readdirSync, readFileSync, statSync } from "node:fs";
import { join } from "node:path";
import type { Context, RuleFunc, Specs } from "./types.js";
import { parseUsage } from "./usage.js";

/**
 * DoFunc executes: it writes only its declared outputs to the context and
 * throws on failure (Go: returns error). It may be async when it does I/O.
 */
export type DoFunc = (ctx: Context, specs: Specs) => void | Promise<void>;

/** FuncKind classifies a registered function (Go reads it from the signature). */
export enum FuncKind {
  Invalid = 0,
  Rule = 1,
  Do = 2,
}

/**
 * FuncEntry is one Registry entry. fn is a rule ((ctx, specs) => [number, unknown])
 * or a do ((ctx, specs) => void | Promise<void>); kind says which, because a
 * TypeScript function carries no signature at run time. usage is YAML with
 * optional `in:` and `out:` maps from a kebab-case name to a Go type name
 * (rules have no `out:`); `in:` may instead hold the single wildcard `"*": T`.
 */
export interface FuncEntry {
  fn: RuleFunc | DoFunc;
  kind: FuncKind;
  usage?: string;
}

/**
 * Registry lists the rule and do functions a package exposes to TANGDOWN, keyed
 * by the function name. Every package exports exactly one, named Funcs.
 */
export type Registry = Record<string, FuncEntry>;

/** funcName returns the name of a function ("" for an anonymous one). */
export function funcName(fn: unknown): string {
  return typeof fn === "function" ? fn.name : "";
}

/** validateEntry checks one entry: kind, name match, usage, and that a rule has no out. Throws on failure. */
export function validateEntry(name: string, e: FuncEntry): void {
  if (typeof e.fn !== "function" || (e.kind !== FuncKind.Rule && e.kind !== FuncKind.Do)) {
    throw new Error(`${name}: Fn must be a rule (ctx, specs) => [number, unknown] or a do (ctx, specs) => void with kind Rule or Do`);
  }
  const got = funcName(e.fn);
  if (got !== name) throw new Error(`${name}: key does not match function name ${got}`);
  let u;
  try {
    u = parseUsage(e.usage ?? "");
  } catch (err) {
    throw new Error(`${name}: ${(err as Error).message}`);
  }
  if (e.kind === FuncKind.Rule && (u.out?.length ?? 0) > 0) throw new Error(`${name}: a rule has no out`);
}

/** registryValidate (Go Registry.Validate) checks every entry; all errors are joined in key order. Throws on failure. */
export function registryValidate(r: Registry): void {
  const errs: string[] = [];
  for (const name of Object.keys(r).sort()) {
    try {
      validateEntry(name, r[name]);
    } catch (e) {
      errs.push((e as Error).message);
    }
  }
  if (errs.length > 0) throw new Error(errs.join("\n"));
}

const ruleDoPattern =
  /^export\s+(?:async\s+)?function\s+([A-Za-z_$][\w$]*)\s*\(\s*[A-Za-z_$][\w$]*\s*:\s*(?:[A-Za-z_$][\w$]*\.)?Context\s*,\s*[A-Za-z_$][\w$]*\s*:\s*(?:[A-Za-z_$][\w$]*\.)?Specs\s*\)\s*:\s*([^{]+?)\s*\{/gm;

/** signatureKind maps a declared return type to a rule or a do. */
function signatureKind(ret: string): FuncKind {
  const r = ret.replace(/\s+/g, "");
  if (r === "void" || r === "Promise<void>") return FuncKind.Do;
  if (r === "[number,unknown]" || r === "[boolean,unknown]" || r === "[number|boolean,unknown]") return FuncKind.Rule;
  return FuncKind.Invalid;
}

/**
 * scanRuleDoFuncs reads the non-test .ts files in dir and returns the
 * exported top-level functions declared with a rule or do signature, by name.
 */
export function scanRuleDoFuncs(dir: string): Map<string, FuncKind> {
  const out = new Map<string, FuncKind>();
  for (const n of readdirSync(dir).sort()) {
    const p = join(dir, n);
    if (statSync(p).isDirectory() || !n.endsWith(".ts") || n.endsWith(".test.ts") || n.endsWith(".d.ts")) continue;
    const src = readFileSync(p, "utf8");
    for (const m of src.matchAll(ruleDoPattern)) {
      const kind = signatureKind(m[2]);
      if (kind !== FuncKind.Invalid) out.set(m[1], kind);
    }
  }
  return out;
}

/**
 * registryCheck (Go Registry.Check) runs registryValidate and then enforces
 * R2 against the source in dir (non-test .ts files): every exported top-level
 * function with a rule or do signature must be in the Registry with that
 * kind, and every Registry key must be such a function declared there.
 * Throws with every problem joined.
 */
export function registryCheck(r: Registry, dir: string): void {
  const declared = scanRuleDoFuncs(dir);
  const errs: string[] = [];
  try {
    registryValidate(r);
  } catch (e) {
    errs.push((e as Error).message);
  }
  for (const [name, kind] of [...declared].sort(([a], [b]) => (a < b ? -1 : a > b ? 1 : 0))) {
    const e = r[name];
    if (!e) errs.push(`${name}: exported rule/do func is missing from Funcs`);
    else if (e.kind !== kind) errs.push(`${name}: kind ${FuncKind[e.kind]} does not match its ${FuncKind[kind]} signature`);
  }
  for (const name of Object.keys(r).sort()) {
    if (!declared.has(name)) errs.push(`${name}: in Funcs but not an exported rule/do func of ${dir}`);
  }
  if (errs.length > 0) throw new Error(errs.join("\n"));
}
