/**
 * CtxRef marks a Context reference inside an InSpec value — at the top or
 * nested in plain objects / arrays at any depth. specsGet (and so arg,
 * optArg) replaces each CtxRef with the value at path in the current Context
 * when it reads the input; the InSpec's own value is never modified.
 * path walks like an InSpec path: the first step is a ctx key, later steps an
 * object key (plain objects: exact; class instances: exact, then
 * case-insensitive).
 *
 *   new InSpec({ name: "opts", value: { "user-id": new CtxRef(["user", "id"]) } })
 *
 * An absent reference is an error for arg; specsGet and optArg treat a
 * top-level one as an absent input and a nested one as null.
 */
export class CtxRef {
  readonly path: string[];
  constructor(path: string[]) { this.path = [...path]; }
}
