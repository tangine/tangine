"""패키지가 TANGDOWN에 내놓는 rule/do 함수 목록과 그 검사 (Go registry.go,
registry_check.go, registry_validate.go, parse_usage*.go, validate_*.go,
kind_of.go, scan_rule_do_funcs.go 등에 대응)."""
from __future__ import annotations

import ast
import inspect
import os
import re
from dataclasses import dataclass, field
from enum import IntEnum
from typing import Any

import yaml

# `in:`에서 "아무 입력 이름"을 뜻하는 이름(Usage `"*": T`). 유일한 in: 항목이어야 한다.
WILDCARD_NAME = "*"

_KEBAB = re.compile(r"^[a-z][a-z0-9]*(-[a-z0-9]+)*$")


class FuncKind(IntEnum):
    INVALID = 0
    RULE = 1  # (ctx: Context, specs: Specs) -> tuple[float, Any]  ((bool, Any)는 옛 꼴)
    DO = 2    # (ctx: Context, specs: Specs) -> None, 실패는 예외


@dataclass
class FuncEntry:
    """Registry 항목 하나. usage는 in:/out: YAML(이름 → Go 형 이름)."""
    fn: Any = None
    usage: str = ""


@dataclass
class Param:
    name: str = ""
    type: str = ""


@dataclass
class Usage:
    in_: list[Param] | None = None
    out: list[Param] | None = None


def _ann_str(a: Any) -> str:
    if a is inspect.Signature.empty:
        return ""
    if isinstance(a, str):
        s = a
    elif a is None or a is type(None):
        s = "None"
    elif isinstance(a, type) and not getattr(a, "__args__", None):
        s = a.__name__
    else:
        s = repr(a)
    return s.replace("typing.", "").replace("tangine.", "").replace(" ", "")


_RULE_RETURNS = {"tuple[float,Any]", "tuple[bool,Any]", "Tuple[float,Any]", "Tuple[bool,Any]"}


def _kind_of_strings(params: list[str], ret: str) -> FuncKind:
    if len(params) != 2 or params[0] != "Context" or params[1] != "Specs":
        return FuncKind.INVALID
    if ret == "None":
        return FuncKind.DO
    if ret in _RULE_RETURNS:
        return FuncKind.RULE
    return FuncKind.INVALID


def kind_of(fn: Any) -> FuncKind:
    """fn이 rule인지 do인지 그 밖인지 형 주석으로 가린다(Go KindOf).

    rule: (ctx: Context, specs: Specs) -> tuple[float, Any] (옛 tuple[bool, Any]도 rule)
    do:   (ctx: Context, specs: Specs) -> None
    """
    if not callable(fn):
        return FuncKind.INVALID
    try:
        sig = inspect.signature(fn)
    except (TypeError, ValueError):
        return FuncKind.INVALID
    ps = list(sig.parameters.values())
    if any(p.kind not in (p.POSITIONAL_ONLY, p.POSITIONAL_OR_KEYWORD) for p in ps):
        return FuncKind.INVALID
    return _kind_of_strings([_ann_str(p.annotation) for p in ps], _ann_str(sig.return_annotation))


def _snake_name(go_name: str) -> str:
    """Go 함수 이름(등록 이름)을 파이썬 함수 이름으로: "JSONStatus" → "json_status"."""
    s = re.sub(r"(?<=[a-z0-9])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])", "_", go_name)
    return s.lower()


def parse_usage(s: str) -> Usage:
    """FuncEntry.usage YAML을 순서대로 읽는다(Go ParseUsage). 틀리면 ValueError."""
    u = Usage()
    try:
        root = yaml.compose(s)
    except yaml.YAMLError as e:
        raise ValueError(f"usage: {e}") from e
    if root is None:
        return u
    if not isinstance(root, yaml.MappingNode):
        raise ValueError("usage: top level must be a map with in/out")
    for k, v in root.value:
        _parse_usage_section(u, k.value, v)
    return u


def _parse_usage_section(u: Usage, key: str, node: Any) -> None:
    if key not in ("in", "out"):
        raise ValueError(f'usage: unknown key "{key}" (want in or out)')
    if (key == "in" and u.in_ is not None) or (key == "out" and u.out is not None):
        raise ValueError(f'usage: duplicate "{key}"')
    params = _parse_usage_params(key, node)
    if key == "in":
        u.in_ = params
    else:
        u.out = params


def _parse_usage_params(section: str, node: Any) -> list[Param]:
    if not isinstance(node, yaml.MappingNode):
        raise ValueError(f"usage: {section} must be a map of name: type")
    params: list[Param] = []
    seen: set[str] = set()
    for k, v in node.value:
        if not isinstance(v, yaml.ScalarNode):
            raise ValueError(
                f'usage: {section}.{k.value}: type must be a string (quote types like "[]T" or "*T")'
            )
        if k.value in seen:
            raise ValueError(f"usage: {section}.{k.value}: duplicate name")
        seen.add(k.value)
        p = Param(name=k.value, type=v.value)
        try:
            _validate_param(section, p)
        except ValueError as e:
            raise ValueError(f"usage: {section}.{k.value}: {e}") from e
        params.append(p)
    if WILDCARD_NAME in seen and len(params) > 1:
        raise ValueError(f'usage: {section}: "{WILDCARD_NAME}" (any input name) must be the only name')
    return params


def _validate_param(section: str, p: Param) -> None:
    if p.name == WILDCARD_NAME and section != "in":
        raise ValueError(f'name "{WILDCARD_NAME}" (any input name) is allowed only in in:')
    if p.name != WILDCARD_NAME and not _KEBAB.match(p.name):
        raise ValueError("name must be lowercase kebab-case")
    if not _is_go_type(p.type):
        raise ValueError(f'type "{p.type}" is not a Go type')


# --- Go 형 식 검사 (go/parser + isTypeExpr 대신 쓰는 작은 하향 파서) ---

_TOKEN = re.compile(r"\s*(\.\.\.|[A-Za-z_][A-Za-z0-9_]*|[0-9]+|[\[\]{}()*.,;]|\S)")


def _tokens(s: str) -> list[str]:
    out: list[str] = []
    pos = 0
    s = s.rstrip()
    while pos < len(s):
        m = _TOKEN.match(s, pos)
        if not m:
            break
        out.append(m.group(1))
        pos = m.end()
    return out


class _TypeParser:
    def __init__(self, toks: list[str]) -> None:
        self.t = toks
        self.i = 0

    def peek(self) -> str:
        return self.t[self.i] if self.i < len(self.t) else ""

    def eat(self, tok: str) -> None:
        if self.peek() != tok:
            raise ValueError(tok)
        self.i += 1

    def ident(self) -> str:
        tok = self.peek()
        if not re.match(r"^[A-Za-z_][A-Za-z0-9_]*$", tok):
            raise ValueError(tok)
        self.i += 1
        return tok

    def balanced(self, open_: str, close: str) -> None:
        self.eat(open_)
        depth = 1
        while depth:
            tok = self.peek()
            if tok == "":
                raise ValueError("eof")
            self.i += 1
            if tok == open_:
                depth += 1
            elif tok == close:
                depth -= 1

    def typ(self) -> None:
        tok = self.peek()
        if tok == "*":
            self.i += 1
            self.typ()
        elif tok == "[":
            self.i += 1
            if self.peek() == "]":
                self.i += 1
            else:
                if not self.peek().isdigit() and self.peek() != "...":
                    raise ValueError(tok)
                self.i += 1
                self.eat("]")
            self.typ()
        elif tok == "map":
            self.i += 1
            self.eat("[")
            self.typ()
            self.eat("]")
            self.typ()
        elif tok == "chan":
            self.i += 1
            self.typ()
        elif tok == "func":
            self.i += 1
            self.params()
            if self.peek() == "(":
                self.params()
            elif self.peek() not in ("", ",", "]", ")"):
                self.typ()
        elif tok in ("interface", "struct"):
            self.i += 1
            self.balanced("{", "}")
        else:
            self.ident()
            if self.peek() == ".":
                self.i += 1
                self.ident()
            if self.peek() == "[":
                self.i += 1
                self.typ()
                while self.peek() == ",":
                    self.i += 1
                    self.typ()
                self.eat("]")

    def params(self) -> None:
        self.eat("(")
        while self.peek() != ")":
            if self.peek() == "...":
                self.i += 1
            self.typ()
            if self.peek() not in (",", ")"):  # 이름 있는 매개변수: name T
                if self.peek() == "...":
                    self.i += 1
                self.typ()
            if self.peek() == ",":
                self.i += 1
        self.eat(")")


def _is_go_type(s: str) -> bool:
    toks = _tokens(s)
    if not toks:
        return False
    p = _TypeParser(toks)
    try:
        p.typ()
    except ValueError:
        return False
    return p.i == len(toks)


# --- 패키지 폴더 훑기 (Go scanRuleDoFuncs) ---

def _rule_do_funcs_in_source(src: str, filename: str) -> list[str]:
    tree = ast.parse(src, filename)
    names: list[str] = []
    for node in tree.body:
        if not isinstance(node, ast.FunctionDef) or node.name.startswith("_"):
            continue
        a = node.args
        if a.vararg or a.kwarg or a.kwonlyargs:
            continue
        params = [_ann_str(ast.unparse(x.annotation)) if x.annotation else "" for x in a.posonlyargs + a.args]
        ret = _ann_str(ast.unparse(node.returns)) if node.returns else ""
        if _kind_of_strings(params, ret) != FuncKind.INVALID:
            names.append(node.name)
    return names


def _scan_rule_do_funcs(dir: str) -> list[str]:
    names: list[str] = []
    for n in os.listdir(dir):
        p = os.path.join(dir, n)
        if os.path.isdir(p) or not n.endswith(".py") or n.startswith("test_") or n == "conftest.py":
            continue
        with open(p, encoding="utf-8") as f:
            names.extend(_rule_do_funcs_in_source(f.read(), p))
    return sorted(names)


def _validate_entry(name: str, e: FuncEntry) -> str | None:
    kind = kind_of(e.fn)
    if kind == FuncKind.INVALID:
        return (f"{name}: fn must be (ctx: Context, specs: Specs) -> tuple[float, Any] "
                "or (ctx: Context, specs: Specs) -> None ((bool, Any) is deprecated)")
    got = getattr(e.fn, "__name__", "")
    if got != _snake_name(name):
        return f"{name}: key does not match function name {got}"
    try:
        u = parse_usage(e.usage)
    except ValueError as err:
        return f"{name}: {err}"
    if kind == FuncKind.RULE and u.out:
        return f"{name}: a rule has no out"
    return None


class Registry(dict):
    """패키지가 TANGDOWN에 내놓는 rule/do 함수. 키는 Go 함수 이름(등록 이름 "F"),
    값은 FuncEntry. 파이썬 함수 이름은 그 snake_case다("IsEmpty" → is_empty)."""

    def _validate_errors(self) -> list[str]:
        return [m for name in sorted(self) if (m := _validate_entry(name, self[name]))]

    def validate(self) -> None:
        """항목마다 꼴·이름·usage를 보고, 틀린 것을 키 순서로 모아 ValueError(줄마다 하나)."""
        errs = self._validate_errors()
        if errs:
            raise ValueError("\n".join(errs))

    def check(self, dir: str) -> None:
        """validate 뒤, dir(패키지 폴더, test_*.py 제외)의 공개 rule/do 함수가
        모두 등록되어 있고 등록된 것이 모두 그런 함수인지 본다(Go Registry.Check)."""
        declared = _scan_rule_do_funcs(dir)
        errs = self._validate_errors()
        by_py = {getattr(self[k].fn, "__name__", ""): k for k in self}
        for py in declared:
            if py not in by_py:
                errs.append(f"{py}: exported rule/do func is missing from Funcs")
        for name in sorted(self):
            if _snake_name(name) not in declared:
                errs.append(f"{name}: in Funcs but not an exported rule/do func of {dir}")
        if errs:
            raise ValueError("\n".join(errs))
