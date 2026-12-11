/**
 * Usage parsing: the YAML `in:`/`out:` maps of a Registry entry.
 * Go parses the YAML with go.yaml.in/yaml/v3 and checks types with
 * go/parser; this port reads the subset a usage needs (block and flow maps
 * and sequences, plain and quoted scalars, comments) and checks Go type
 * expressions with a small parser, so the package stays dependency-free.
 */

/** WildcardName is the `in:` name meaning "any input name" (`"*": T`). It must be the only `in:` entry. */
export const WildcardName = "*";

/** Param is one `in:` or `out:` entry of a Usage. Name "*" (only in `in:`) means any input name. */
export interface Param {
  name: string;
  type: string;
}

/** Usage is the parsed form of FuncEntry.usage, in source order. An absent section is undefined. */
export interface Usage {
  in?: Param[];
  out?: Param[];
}

type Node =
  | { kind: "scalar"; value: string }
  | { kind: "map"; entries: [Node, Node][] }
  | { kind: "seq"; items: Node[] };

const kebabPattern = /^[a-z][a-z0-9]*(-[a-z0-9]+)*$/;

/**
 * parseUsage parses a usage YAML document. The top level is a map with only
 * the keys `in` and `out`; each is a map from a kebab-case name to a Go type
 * name. An empty string is an empty Usage. The quoted name "*" in `in:` is a
 * wildcard and must be the only `in:` entry. Throws on failure.
 */
export function parseUsage(s: string): Usage {
  let root: Node | undefined;
  try {
    root = parseYAML(s);
  } catch (e) {
    throw new Error(`usage: ${(e as Error).message}`);
  }
  const u: Usage = {};
  if (root === undefined) return u;
  if (root.kind !== "map") throw new Error("usage: top level must be a map with in/out");
  for (const [k, v] of root.entries) {
    parseUsageSection(u, k.kind === "scalar" ? k.value : "", v);
  }
  return u;
}

function parseUsageSection(u: Usage, key: string, node: Node): void {
  if (key !== "in" && key !== "out") {
    throw new Error(`usage: unknown key ${JSON.stringify(key)} (want in or out)`);
  }
  if (u[key] !== undefined) throw new Error(`usage: duplicate ${JSON.stringify(key)}`);
  u[key] = parseUsageParams(key, node);
}

function parseUsageParams(section: string, node: Node): Param[] {
  if (node.kind !== "map") throw new Error(`usage: ${section} must be a map of name: type`);
  const params: Param[] = [];
  const seen = new Set<string>();
  for (const [k, v] of node.entries) {
    const name = k.kind === "scalar" ? k.value : "";
    if (v.kind !== "scalar") {
      throw new Error(`usage: ${section}.${name}: type must be a string (quote types like "[]T" or "*T")`);
    }
    if (seen.has(name)) throw new Error(`usage: ${section}.${name}: duplicate name`);
    seen.add(name);
    const p = { name, type: v.value };
    try {
      validateParam(section, p);
    } catch (e) {
      throw new Error(`usage: ${section}.${name}: ${(e as Error).message}`);
    }
    params.push(p);
  }
  if (seen.has(WildcardName) && params.length > 1) {
    throw new Error(`usage: ${section}: ${JSON.stringify(WildcardName)} (any input name) must be the only name`);
  }
  return params;
}

/** validateParam rejects names that are not lowercase kebab-case and types that are not a Go type expression. */
export function validateParam(section: string, p: Param): void {
  if (p.name === WildcardName && section !== "in") {
    throw new Error(`name ${JSON.stringify(WildcardName)} (any input name) is allowed only in in:`);
  }
  if (p.name !== WildcardName && !kebabPattern.test(p.name)) {
    throw new Error("name must be lowercase kebab-case");
  }
  if (!isGoType(p.type)) throw new Error(`type ${JSON.stringify(p.type)} is not a Go type`);
}

// ---- Go type expressions -------------------------------------------------

/** isGoType reports whether s parses as a Go type expression (named, qualified, pointer, slice/array, map, chan, func, interface, struct, generic). */
export function isGoType(s: string): boolean {
  const toks = s.match(/\s+|[A-Za-z_][A-Za-z0-9_]*|[0-9]+|<-|\.\.\.|./g) ?? [];
  const t = toks.filter(x => !/^\s+$/.test(x));
  let i = 0;
  const peek = () => t[i];
  const eat = (x: string) => { if (t[i] !== x) throw 0; i++; };
  const isIdent = (x: string | undefined) => x !== undefined && /^[A-Za-z_]/.test(x);
  const skipBalanced = (open: string, close: string) => {
    eat(open);
    let depth = 1;
    while (depth > 0) {
      const x = t[i++];
      if (x === undefined) throw 0;
      if (x === open) depth++;
      else if (x === close) depth--;
    }
  };
  const typ = (): void => {
    const x = peek();
    if (x === "*") { i++; typ(); return; }
    if (x === "(") { i++; typ(); eat(")"); return; }
    if (x === "[") {
      i++;
      if (peek() === "]") { i++; typ(); return; }
      if (peek() === "..." || /^[0-9]+$/.test(peek() ?? "") || isIdent(peek())) { i++; eat("]"); typ(); return; }
      throw 0;
    }
    if (x === "map") { i++; eat("["); typ(); eat("]"); typ(); return; }
    if (x === "chan") { i++; if (peek() === "<-") i++; typ(); return; }
    if (x === "<-") { i++; eat("chan"); typ(); return; }
    if (x === "func") {
      i++;
      skipBalanced("(", ")");
      if (peek() === "(") skipBalanced("(", ")");
      else if (peek() !== undefined && peek() !== "]" && peek() !== "," && peek() !== ")") typ();
      return;
    }
    if (x === "interface" || x === "struct") { i++; skipBalanced("{", "}"); return; }
    if (!isIdent(x)) throw 0;
    i++;
    if (peek() === ".") { i++; if (!isIdent(peek())) throw 0; i++; }
    if (peek() === "[") {
      i++;
      typ();
      while (peek() === ",") { i++; typ(); }
      eat("]");
    }
  };
  try {
    typ();
    return i === t.length;
  } catch {
    return false;
  }
}

// ---- YAML subset ---------------------------------------------------------

interface Line { indent: number; text: string; }

/** parseYAML parses the YAML subset a usage uses. undefined for an empty document. */
function parseYAML(src: string): Node | undefined {
  const lines: Line[] = [];
  for (const raw of src.replace(/\t/g, "  ").split(/\r?\n/)) {
    const text = stripComment(raw).replace(/\s+$/, "");
    if (text.trim() === "" || text.trim() === "---") continue;
    lines.push({ indent: text.length - text.trimStart().length, text: text.trimStart() });
  }
  if (lines.length === 0) return undefined;
  const [node, next] = parseBlock(lines, 0, lines[0].indent);
  if (next !== lines.length) throw new Error(`yaml: line ${next + 1}: did not find expected key`);
  return node;
}

function stripComment(s: string): string {
  let q: string | null = null;
  for (let i = 0; i < s.length; i++) {
    const c = s[i];
    if (q) {
      if (c === "\\" && q === '"') { i++; continue; }
      if (c === q) q = null;
    } else if (c === '"' || c === "'") {
      q = c;
    } else if (c === "#" && (i === 0 || /\s/.test(s[i - 1]))) {
      return s.slice(0, i);
    }
  }
  return s;
}

function parseBlock(lines: Line[], start: number, indent: number): [Node, number] {
  const first = lines[start];
  if (first.text.startsWith("- ") || first.text === "-") return parseBlockSeq(lines, start, indent);
  const kv = splitKey(first.text);
  if (kv === undefined) {
    if (start + 1 < lines.length && lines[start + 1].indent >= indent) {
      throw new Error(`yaml: line ${start + 2}: mapping values are not allowed in this context`);
    }
    return [parseFlow(first.text), start + 1];
  }
  const entries: [Node, Node][] = [];
  let i = start;
  while (i < lines.length && lines[i].indent === indent) {
    const pair = splitKey(lines[i].text);
    if (pair === undefined) throw new Error(`yaml: line ${i + 1}: could not find expected ':'`);
    const [key, rest] = pair;
    i++;
    if (rest !== "") {
      entries.push([key, parseFlow(rest)]);
    } else if (i < lines.length && lines[i].indent > indent) {
      const [child, next] = parseBlock(lines, i, lines[i].indent);
      entries.push([key, child]);
      i = next;
    } else {
      entries.push([key, { kind: "scalar", value: "" }]);
    }
  }
  if (i < lines.length && lines[i].indent > indent) {
    throw new Error(`yaml: line ${i + 1}: mapping values are not allowed in this context`);
  }
  return [{ kind: "map", entries }, i];
}

function parseBlockSeq(lines: Line[], start: number, indent: number): [Node, number] {
  const items: Node[] = [];
  let i = start;
  while (i < lines.length && lines[i].indent === indent && (lines[i].text.startsWith("- ") || lines[i].text === "-")) {
    const rest = lines[i].text.slice(1).trim();
    i++;
    if (rest !== "") items.push(parseFlow(rest));
    else if (i < lines.length && lines[i].indent > indent) {
      const [child, next] = parseBlock(lines, i, lines[i].indent);
      items.push(child);
      i = next;
    } else items.push({ kind: "scalar", value: "" });
  }
  return [{ kind: "seq", items }, i];
}

/** splitKey splits "key: rest" (key plain or quoted); undefined when the line is not a map entry. */
function splitKey(text: string): [Node, string] | undefined {
  if (text.startsWith("{") || text.startsWith("[")) return undefined;
  if (text.startsWith('"') || text.startsWith("'")) {
    const [key, end] = readQuoted(text, 0);
    const after = text.slice(end).trimStart();
    if (!after.startsWith(":")) return undefined;
    return [{ kind: "scalar", value: key }, after.slice(1).trim()];
  }
  const m = /^([^:]*?):(\s+|$)/.exec(text);
  if (!m) return undefined;
  return [{ kind: "scalar", value: m[1].trim() }, text.slice(m[0].length).trim()];
}

function readQuoted(s: string, at: number): [string, number] {
  const q = s[at];
  let out = "";
  let i = at + 1;
  while (i < s.length) {
    const c = s[i];
    if (q === "'" && c === "'" && s[i + 1] === "'") { out += "'"; i += 2; continue; }
    if (c === q) return [out, i + 1];
    if (q === '"' && c === "\\") {
      const n = s[i + 1];
      out += n === "n" ? "\n" : n === "t" ? "\t" : n;
      i += 2;
      continue;
    }
    out += c;
    i++;
  }
  throw new Error("yaml: found unexpected end of stream");
}

/** parseFlow parses a scalar or a flow map/sequence that fills the whole text. */
function parseFlow(text: string): Node {
  const p = { s: text, i: 0 };
  const node = flowValue(p, false);
  skipWS(p);
  if (p.i !== p.s.length) throw new Error(`yaml: did not find expected <document start>`);
  return node;
}

function skipWS(p: { s: string; i: number }): void {
  while (p.i < p.s.length && /\s/.test(p.s[p.i])) p.i++;
}

function flowValue(p: { s: string; i: number }, inFlow: boolean): Node {
  skipWS(p);
  const c = p.s[p.i];
  if (c === undefined) {
    if (inFlow) throw new Error("yaml: did not find expected node content");
    return { kind: "scalar", value: "" };
  }
  if (c === "{") {
    p.i++;
    const entries: [Node, Node][] = [];
    skipWS(p);
    if (p.s[p.i] === "}") { p.i++; return { kind: "map", entries }; }
    for (;;) {
      const k = flowScalar(p, true);
      skipWS(p);
      let v: Node = { kind: "scalar", value: "" };
      if (p.s[p.i] === ":") { p.i++; v = flowValue(p, true); }
      entries.push([k, v]);
      skipWS(p);
      if (p.s[p.i] === ",") { p.i++; continue; }
      if (p.s[p.i] === "}") { p.i++; return { kind: "map", entries }; }
      throw new Error("yaml: did not find expected ',' or '}'");
    }
  }
  if (c === "[") {
    p.i++;
    const items: Node[] = [];
    skipWS(p);
    if (p.s[p.i] === "]") { p.i++; return { kind: "seq", items }; }
    for (;;) {
      items.push(flowValue(p, true));
      skipWS(p);
      if (p.s[p.i] === ",") { p.i++; continue; }
      if (p.s[p.i] === "]") { p.i++; return { kind: "seq", items }; }
      throw new Error("yaml: did not find expected ',' or ']'");
    }
  }
  return flowScalar(p, inFlow);
}

function flowScalar(p: { s: string; i: number }, inFlow: boolean): Node {
  skipWS(p);
  const c = p.s[p.i];
  if (c === '"' || c === "'") {
    const [v, end] = readQuoted(p.s, p.i);
    p.i = end;
    return { kind: "scalar", value: v };
  }
  if (c === undefined) throw new Error("yaml: did not find expected node content");
  const start = p.i;
  while (p.i < p.s.length) {
    const ch = p.s[p.i];
    if (inFlow && (ch === "," || ch === "}" || ch === "]" || ch === "{" || ch === "[")) break;
    if (ch === ":" && (p.i + 1 === p.s.length || /\s/.test(p.s[p.i + 1]) || inFlow)) {
      if (inFlow) break;
      throw new Error("yaml: mapping values are not allowed in this context");
    }
    p.i++;
  }
  return { kind: "scalar", value: p.s.slice(start, p.i).trim() };
}
