import { describe, it, expect } from "vitest";
import {
  arg, optArg, specsGet, specsSet, newContext, InSpec, OutSpec, CtxRef,
  StringListSpec, newStringListSpec, type Specs, type TypeCheck,
} from "../src/index.js";
import { castArg, specsInput } from "../src/arg.js";
import { readPath, readRef, resolveRefs, stepInto, validatePath, writePath } from "../src/ctx-path.js";

const str: TypeCheck<string> = { name: "string", is: (v): v is string => typeof v === "string" };
const int64: TypeCheck<number> = { name: "int64", is: (v): v is number => Number.isInteger(v) };
const obj: TypeCheck<Record<string, unknown>> = {
  name: "map[string]any", is: (v): v is Record<string, unknown> => typeof v === "object" && v !== null && !Array.isArray(v),
};
const arr: TypeCheck<unknown[]> = { name: "[]any", is: (v): v is unknown[] => Array.isArray(v) };
const ref = (...p: string[]) => new CtxRef(p);

class Holder { UserID: string; constructor(u: string) { this.UserID = u; } }

describe("InSpec / OutSpec", () => {
  it("SpecName: in and out specs of one name differ", () => {
    expect(new InSpec({ name: "a" }).specName()).toBe("in:a");
    expect(new OutSpec({ name: "total" }).specName()).toBe("out:total");
  });

  it("InSpec.validate", () => {
    for (const s of [new InSpec({ name: "a", value: "x" }), new InSpec({ name: "a", path: ["k"] }), new InSpec({ name: "a", path: ["k", "j"] })]) {
      expect(() => s.validate()).not.toThrow();
    }
    for (const s of [new InSpec({ name: "" }), new InSpec({ name: "a", path: ["a", "b", "c"] }), new InSpec({ name: "a", path: [""] })]) {
      expect(() => s.validate()).toThrow();
    }
  });

  it("OutSpec.validate: path required, empty name rejected", () => {
    expect(() => new OutSpec({ name: "a", path: ["a", "b"] }).validate()).not.toThrow();
    expect(() => new OutSpec({ name: "", path: ["a"] }).validate()).toThrow();
    expect(() => new OutSpec({ name: "a" }).validate()).toThrow();
  });

  it("InSpec.resolve", () => {
    const ctx = newContext();
    ctx.set("k", "v");
    let r = new InSpec({ name: "a", path: ["k"] }).resolve(ctx);
    expect([r.value, r.ok, r.missing]).toEqual(["v", true, []]);
    expect(new InSpec({ name: "a", path: ["none"] }).resolve(ctx).ok).toBe(false);
    r = new InSpec({ name: "a", value: [ref("k")] }).resolve(ctx);
    expect([r.value, r.ok, r.missing]).toEqual([["v"], true, []]);
    r = new InSpec({ name: "a", value: ref("none", "x") }).resolve(ctx);
    expect([r.value, r.ok, r.missing]).toEqual([null, false, ["none.x"]]);
    r = new InSpec({ name: "a", value: [ref("none")] }).resolve(ctx);
    expect([r.value, r.ok, r.missing]).toEqual([[null], true, ["none"]]);
  });
});

describe("specs", () => {
  it("specsInput skips an OutSpec of the same name", () => {
    const specs: Specs = [new OutSpec({ name: "a" }), new InSpec({ name: "b" }), new InSpec({ name: "a", value: 1 })];
    expect(specsInput(specs, "a")?.value).toBe(1);
    expect(specsInput(specs, "none")).toBeUndefined();
  });

  it("specsGet", () => {
    const ctx = newContext();
    ctx.set("exam-list", [1]);
    const specs: Specs = [new OutSpec({ name: "list", path: ["x"] }), new InSpec({ name: "key", value: "money" }), new InSpec({ name: "list", path: ["exam-list"] })];
    expect(specsGet(specs, ctx, "key")).toEqual(["money", true]);
    expect(specsGet(specs, ctx, "list")).toEqual([[1], true]);
    const nested: Specs = [new InSpec({ name: "opts", value: { ids: [ref("exam-list")] } })];
    expect(specsGet(nested, ctx, "opts")).toEqual([{ ids: [[1]] }, true]);
    expect(specsGet([new InSpec({ name: "r", value: ref("none") })], ctx, "r")[1]).toBe(false);
    expect(specsGet([new InSpec({ name: "r", value: [ref("none")] })], ctx, "r")).toEqual([[null], true]);
    expect(specsGet(specs, ctx, "none")[1]).toBe(false);
  });

  it("specsSet", () => {
    const ctx = newContext();
    const specs: Specs = [new InSpec({ name: "total", path: ["in"] }), new OutSpec({ name: "total", path: ["sum"] }), new OutSpec({ name: "bad" })];
    specsSet(specs, ctx, "total", 3);
    expect(ctx.get("sum")).toBe(3);
    expect(ctx.get("in")).toBeUndefined();
    expect(() => specsSet(specs, ctx, "none", 1)).not.toThrow();
    expect(() => specsSet(specs, ctx, "bad", 1)).toThrow();
  });
});

describe("arg / optArg", () => {
  it("arg", () => {
    const ctx = newContext();
    ctx.set("user", { id: 7, nick: null });
    ctx.set("null", null);
    const specs: Specs = [
      new InSpec({ name: "code", value: 403 }),
      new InSpec({ name: "id", path: ["user", "id"] }),
      new InSpec({ name: "gone", path: ["user", "none"] }),
      new InSpec({ name: "null-path", path: ["null"] }),
      new InSpec({ name: "null-field", path: ["user", "nick"] }),
      new InSpec({ name: "null-lit" }),
      new InSpec({ name: "top-ref", value: ref("none") }),
      new InSpec({ name: "top-ref-nil", value: ref("user", "nick") }),
      new InSpec({ name: "map-ref", value: { a: ref("user", "id"), b: ref("x", "y") } }),
      new InSpec({ name: "slice-ref", value: [ref("user", "id"), { c: ref("z") }] }),
      new InSpec({ name: "ok-ref", value: { a: ref("user", "id"), n: ref("user", "nick") } }),
    ];
    expect(arg(ctx, specs, "code", int64)).toBe(403);
    expect(arg(ctx, specs, "id", int64)).toBe(7);
    expect(arg(ctx, specs, "ok-ref", obj)).toEqual({ a: 7, n: null });
    const cases: [string, string][] = [
      ["none", `missing input "none"`],
      ["gone", `missing input "gone": path user.none absent`],
      ["null-path", `input "null-path": nil value`],
      ["null-field", `input "null-field": nil value`],
      ["null-lit", `input "null-lit": nil value`],
      ["top-ref", `input "top-ref": unresolved ref none`],
      ["top-ref-nil", `input "top-ref-nil": nil value`],
      ["map-ref", `input "map-ref": unresolved ref x.y`],
      ["slice-ref", `input "slice-ref": unresolved ref z`],
      ["code", `input "code": want string, got int64`],
    ];
    for (const [name, want] of cases) {
      expect(() => arg(ctx, specs, name, str), name).toThrow(want);
    }
    const multi: Specs = [new InSpec({ name: "m", value: { b: ref("q"), a: ref("p") } })];
    expect(() => arg(ctx, multi, "m")).toThrow("unresolved ref p, q");
  });

  it("optArg", () => {
    const ctx = newContext();
    ctx.set("user", { id: 7, nick: null });
    const specs: Specs = [
      new InSpec({ name: "ttl", value: 60 }),
      new InSpec({ name: "gone", path: ["user", "none"] }),
      new InSpec({ name: "null-field", path: ["user", "nick"] }),
      new InSpec({ name: "null-lit" }),
      new InSpec({ name: "top-ref", value: ref("none") }),
      new InSpec({ name: "map-ref", value: { a: ref("user", "id"), b: ref("x") } }),
      new InSpec({ name: "slice-ref", value: [ref("user", "id"), ref("x")] }),
    ];
    expect(optArg(ctx, specs, "ttl", int64)).toBe(60);
    for (const name of ["none", "gone", "null-field", "null-lit", "top-ref"]) {
      expect(optArg(ctx, specs, name, int64), name).toBeNull();
    }
    expect(optArg(ctx, specs, "map-ref", obj)).toEqual({ a: 7, b: null });
    expect(optArg(ctx, specs, "slice-ref", arr)).toEqual([7, null]);
    expect(() => optArg(ctx, specs, "ttl", str)).toThrow();
  });

  it("castArg", () => {
    expect(castArg("a", null, str)).toBeNull();
    expect(castArg("a", "x", str)).toBe("x");
    expect(() => castArg("a", 1, str)).toThrow();
  });
});

describe("ctx paths", () => {
  it("readPath", () => {
    const ctx = newContext();
    ctx.set("user", { "user-id": 7 });
    expect(readPath(ctx, ["user"])[1]).toBe(true);
    expect(readPath(ctx, ["none", "x"])[1]).toBe(false);
    expect(readPath(ctx, ["user", "user-id"])).toEqual([7, true]);
  });

  it("readRef", () => {
    const ctx = newContext();
    ctx.set("user", { profile: new Holder("u7") });
    expect(readRef(ctx, [])[1]).toBe(false);
    expect(readRef(ctx, ["user", "profile", "UserID"])).toEqual(["u7", true]);
    expect(readRef(ctx, ["none", "x"])[1]).toBe(false);
    expect(readRef(ctx, ["user", "none", "x"])[1]).toBe(false);
  });

  it("stepInto", () => {
    const h = new Holder("u1");
    const cases: [unknown, string, unknown, boolean][] = [
      [{ a: 1 }, "a", 1, true],
      [{}, "a", undefined, false],
      [h, "UserID", "u1", true],
      [h, "userid", "u1", true],
      [null, "UserID", undefined, false],
      [42, "x", undefined, false],
      [h, "missing", undefined, false],
      [{ UserID: 1 }, "userid", undefined, false],
    ];
    for (const [cur, step, want, ok] of cases) {
      expect(stepInto(cur, step)).toEqual([want, ok]);
    }
  });

  it("writePath: copy-on-write into a plain object", () => {
    const ctx = newContext();
    writePath(ctx, ["a"], 1);
    writePath(ctx, ["user", "token"], "t");
    const old = ctx.get("user") as Record<string, unknown>;
    writePath(ctx, ["user", "id"], 1);
    const m = ctx.get("user") as Record<string, unknown>;
    expect(m).toEqual({ token: "t", id: 1 });
    expect(Object.keys(old)).toHaveLength(1);
    expect(() => writePath(ctx, ["a", "b"], 2)).toThrow();
  });

  it("validatePath", () => {
    expect(() => validatePath("in", "a", ["x"])).not.toThrow();
    expect(() => validatePath("in", "a", ["x", "y"])).not.toThrow();
    expect(() => validatePath("in", "a", [])).toThrow();
    expect(() => validatePath("in", "a", ["x", "y", "z"])).toThrow();
    expect(() => validatePath("in", "a", ["x", ""])).toThrow();
  });

  it("resolveRefs", () => {
    const ctx = newContext();
    ctx.set("user", { id: 7 });
    const miss: string[] = [];
    expect(resolveRefs(ctx, ref("user", "id"), miss)).toEqual([7, true]);
    expect(resolveRefs(ctx, ref("none"), miss)).toEqual([null, true]);
    expect(miss).toEqual(["none"]);
    const input = { opts: { "user-id": ref("user", "id") }, list: [1, ref("user", "id")] };
    const [v, changed] = resolveRefs(ctx, input, miss);
    expect(changed).toBe(true);
    expect(v).toEqual({ opts: { "user-id": 7 }, list: [1, 7] });
    expect(miss).toHaveLength(1);
    expect(input.opts["user-id"]).toBeInstanceOf(CtxRef);
    expect(resolveRefs(ctx, "money", miss)).toEqual(["money", false]);
    const plain = { x: 1 };
    expect(resolveRefs(ctx, plain, miss)[0]).toBe(plain);
    const plainArr = [1, 2];
    expect(resolveRefs(ctx, plainArr, miss)[0]).toBe(plainArr);
  });
});

describe("StringListSpec", () => {
  it("name, validity and copies", () => {
    expect(newStringListSpec("roles", ["admin"]).specName()).toBe("roles");
    expect(new StringListSpec().specName()).toBe("");
    const input = ["a"];
    const s = newStringListSpec("list", input);
    input[0] = "changed";
    const out = s.stringList();
    out[0] = "also changed";
    expect(s.stringList()[0]).toBe("a");
    expect(() => s.validate()).not.toThrow();
    expect(() => newStringListSpec("", []).validate()).toThrow("name is empty");
  });
});
