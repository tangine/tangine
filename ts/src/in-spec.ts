import type { Context, Spec } from "./types.js";
import { CtxRef } from "./ctx-ref.js";
import { readPath, resolveRefs, validatePath } from "./ctx-path.js";

/**
 * InSpec passes one named input to a rule or do. When path is set (1 or 2
 * steps) the value is read from the Context at call time; otherwise value is
 * the literal (string, number, ...). An omitted value is null (nil).
 *
 *   new InSpec({ name: "list", path: ["exam-list"] })
 *   new InSpec({ name: "key", value: "money" })
 */
export class InSpec implements Spec {
  readonly name: string;
  readonly path?: string[];
  readonly value?: unknown;

  constructor(s: { name: string; path?: string[]; value?: unknown }) {
    this.name = s.name;
    if (s.path !== undefined && s.path.length > 0) this.path = [...s.path];
    if (s.value !== undefined) this.value = s.value;
  }

  /** "in:" + name, so an input never collides with an output. */
  specName(): string { return "in:" + this.name; }

  /** Requires a name and, when path is set, 1–2 non-empty steps. Throws on failure. */
  validate(): void {
    if (this.name === "") throw new Error("in spec: name is empty");
    if (this.path === undefined || this.path.length === 0) return;
    validatePath("in", this.name, this.path);
  }

  /**
   * The input's current value: ok is false when its path is absent, or when
   * its value is itself a CtxRef whose path is absent. missing lists the paths
   * ("a.b") of the CtxRefs in value that did not resolve; a nested one is null
   * in the copy.
   */
  resolve(ctx: Context): { value: unknown; ok: boolean; missing: string[] } {
    if (this.path !== undefined && this.path.length > 0) {
      const [v, ok] = readPath(ctx, this.path);
      return { value: v, ok, missing: [] };
    }
    const missing: string[] = [];
    const [v] = resolveRefs(ctx, this.value ?? null, missing);
    const isRef = this.value instanceof CtxRef;
    return { value: v, ok: !isRef || missing.length === 0, missing };
  }
}
