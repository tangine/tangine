import { describe, it, expect } from "vitest";
import { mkdtempSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import {
  parseUsage, registryValidate, registryCheck, FuncKind, funcName, WildcardName,
  type Context, type Specs, type Registry,
} from "../src/index.js";
import { validateEntry } from "../src/registry.js";
import { isGoType, validateParam } from "../src/usage.js";

function RegRule(_ctx: Context, _specs: Specs): [number, unknown] { return [1, null]; }
function RegBool(_ctx: Context, _specs: Specs): [boolean, unknown] { return [true, null]; }
function RegDo(_ctx: Context, _specs: Specs): void {}

describe("parseUsage", () => {
  it("parses in/out in order and reports each top-level error", () => {
    expect(parseUsage("in:\n  list: \"[]map[string]any\"\n  key: string\nout:\n  total: int64\n")).toEqual({
      in: [{ name: "list", type: "[]map[string]any" }, { name: "key", type: "string" }],
      out: [{ name: "total", type: "int64" }],
    });
    expect(parseUsage("")).toEqual({});
    const bad: Record<string, string> = {
      "in: [": "usage:",
      "just text": "top level",
      "foo: {}": "unknown key",
      "in:\n  A: string": "kebab",
    };
    for (const [src, msg] of Object.entries(bad)) expect(() => parseUsage(src), src).toThrow(msg);
  });

  it("sections", () => {
    const cases: Record<string, string> = {
      "in: {}\nin: {}": "duplicate \"in\"",
      "out: {}\nout: {}": "duplicate \"out\"",
      "in: {}\nout: {}\nx: 1": "unknown key \"x\"",
      "out: 3": "must be a map",
    };
    for (const [src, msg] of Object.entries(cases)) expect(() => parseUsage(src), src).toThrow(msg);
    const u = parseUsage("out:\n  a: int64\nin:\n  b: string\n");
    expect(u.out![0].name).toBe("a");
    expect(u.in![0].name).toBe("b");
  });

  it("params", () => {
    const cases: Record<string, string> = {
      "in: [a]": "must be a map",
      "in:\n  a: [x]": "type must be a string",
      "in:\n  a: string\n  a: int64": "duplicate name",
      "in:\n  user-id: \"1+2\"": "not a Go type",
      "in:\n  \"*\": any\n  a: int64": "must be the only name",
      "in:\n  a: int64\n  \"*\": any": "must be the only name",
      "out:\n  \"*\": any": "allowed only in in:",
    };
    for (const [src, msg] of Object.entries(cases)) expect(() => parseUsage(src), src).toThrow(msg);
    const u = parseUsage("in:\n  token-hash: string\n  user-id: int64\n");
    expect(u.in).toHaveLength(2);
    expect(u.in![1].name).toBe("user-id");
    expect(parseUsage("in:\n  \"*\": any\n").in).toEqual([{ name: WildcardName, type: "any" }]);
  });

  it("validateParam", () => {
    const good = [["a", "string"], ["user-id", "int64"], ["x2-y", "[]map[string]any"], ["t", "*time.Time"], ["*", "any"]];
    for (const [name, type] of good) expect(() => validateParam("in", { name, type }), name).not.toThrow();
    const bad = [["userId", "string"], ["a_b", "string"], ["-a", "string"], ["a-", "string"], ["a", "[["], ["a", "1"], ["a", ""], ["*", "1"]];
    for (const [name, type] of bad) expect(() => validateParam("in", { name, type }), `${name} ${type}`).toThrow();
    expect(() => validateParam("out", { name: "*", type: "any" })).toThrow();
  });

  it("isGoType", () => {
    for (const t of ["string", "[]byte", "map[string]map[string]any", "*Budget", "time.Time", "[]Coupon", "chan int", "func(int) error", "interface{}", "Page[T]"]) {
      expect(isGoType(t), t).toBe(true);
    }
    for (const t of ["", "1", "1+2", "[[", "map[string]", "a.b.c"]) expect(isGoType(t), t).toBe(false);
  });
});

describe("registry", () => {
  it("funcName", () => {
    expect(funcName(RegRule)).toBe("RegRule");
    expect(funcName(42)).toBe("");
  });

  it("validateEntry", () => {
    const cases: [string, Parameters<typeof validateEntry>[1], string][] = [
      ["RegDo", { fn: RegDo, kind: FuncKind.Do, usage: "out:\n  x: int64\n" }, ""],
      ["X", { fn: RegDo, kind: FuncKind.Invalid }, "Fn must be"],
      ["Other", { fn: RegDo, kind: FuncKind.Do }, "does not match"],
      ["RegDo", { fn: RegDo, kind: FuncKind.Do, usage: "in:\n  Bad: string\n" }, "kebab"],
      ["RegRule", { fn: RegRule, kind: FuncKind.Rule, usage: "out:\n  x: int64\n" }, "rule has no out"],
    ];
    for (const [name, e, msg] of cases) {
      if (msg === "") expect(() => validateEntry(name, e)).not.toThrow();
      else expect(() => validateEntry(name, e), name).toThrow(msg);
    }
  });

  it("registryValidate: valid registry passes; bad entries reported in key order", () => {
    const ok: Registry = {
      RegRule: { fn: RegRule, kind: FuncKind.Rule, usage: "in:\n  a: string\n" },
      RegBool: { fn: RegBool, kind: FuncKind.Rule, usage: "in:\n  \"*\": any\n" },
      RegDo: { fn: RegDo, kind: FuncKind.Do, usage: "in:\n  a: string\nout:\n  a: int64\n" },
    };
    expect(() => registryValidate(ok)).not.toThrow();
    const bad = { B: { fn: 1, kind: FuncKind.Do }, A: { fn: RegDo, kind: FuncKind.Do } } as unknown as Registry;
    let msg = "";
    try { registryValidate(bad); } catch (e) { msg = (e as Error).message; }
    expect(msg.indexOf("A:")).toBeGreaterThanOrEqual(0);
    expect(msg.indexOf("A:")).toBeLessThan(msg.indexOf("B:"));
  });

  it("registryCheck: matching registry passes; missing, extra, invalid, wrong kind, and scan errors fail", () => {
    const dir = mkdtempSync(join(tmpdir(), "toulmin-reg-"));
    writeFileSync(join(dir, "a.ts"),
      "import type { Context, Specs } from \"toulmin\";\n" +
      "export function RegRule(ctx: Context, specs: Specs): [number, unknown] { return [1, null]; }\n" +
      "export function RegDo(ctx: Context, specs: Specs): void {}\n" +
      "function hidden(ctx: Context, specs: Specs): void {}\n");
    writeFileSync(join(dir, "a.test.ts"), "export function RegTest(ctx: Context, specs: Specs): void {}\n");
    const full: Registry = { RegRule: { fn: RegRule, kind: FuncKind.Rule }, RegDo: { fn: RegDo, kind: FuncKind.Do } };
    expect(() => registryCheck(full, dir)).not.toThrow();
    let msg = "";
    try {
      registryCheck({ RegRule: { fn: RegRule, kind: FuncKind.Do }, RegBool: { fn: RegBool, kind: FuncKind.Rule, usage: "x: 1" } }, dir);
    } catch (e) { msg = (e as Error).message; }
    for (const want of ["RegDo: exported rule/do func is missing", "RegBool: in Funcs but not", "RegBool: usage", "RegRule: kind Do does not match its Rule signature"]) {
      expect(msg).toContain(want);
    }
    expect(() => registryCheck(full, join(dir, "missing"))).toThrow();
  });
});
