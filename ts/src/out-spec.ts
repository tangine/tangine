import type { Spec } from "./types.js";
import { validatePath } from "./ctx-path.js";

/**
 * OutSpec tells a do where to write one named output.
 *
 *   new OutSpec({ name: "total", path: ["total"] })
 */
export class OutSpec implements Spec {
  readonly name: string;
  readonly path: string[];

  constructor(s: { name: string; path?: string[] }) {
    this.name = s.name;
    this.path = [...(s.path ?? [])];
  }

  /** "out:" + name, so an output never collides with an input. */
  specName(): string { return "out:" + this.name; }

  /** Requires a name and a ctx path of 1–2 non-empty steps. Throws on failure. */
  validate(): void {
    if (this.name === "") throw new Error("out spec: name is empty");
    validatePath("out", this.name, this.path);
    if (this.path[0] === "judgments") throw new Error("judgments is read-only");
  }
}
