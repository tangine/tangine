import type { Spec } from "./types.js";

/** StringLister exposes a structured string list to comparison engines. */
export interface StringLister {
  stringList(): string[];
}

/** StringListSpec is the built-in Spec produced by syntax-directed list definitions. */
export class StringListSpec implements Spec, StringLister {
  readonly #name: string;
  readonly #items: string[];

  constructor(name = "", items: string[] = []) {
    this.#name = name;
    this.#items = [...items];
  }

  /** The list Spec's name. */
  specName(): string { return this.#name; }

  /** A copy, so callers cannot mutate the criterion in place. */
  stringList(): string[] { return [...this.#items]; }

  /** Rejects a list Spec with an empty name. */
  validate(): void {
    if (this.#name === "") throw new Error("string list Spec name is empty");
  }

  toJSON(): unknown { return { name: this.#name, items: this.#items }; }
}

/** newStringListSpec constructs a list Spec without retaining the caller's array. */
export function newStringListSpec(name: string, items: string[]): StringListSpec {
  return new StringListSpec(name, items);
}
