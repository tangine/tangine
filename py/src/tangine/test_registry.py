"""Go registry_check_test, registry_validate_test, parse_usage*_test,
validate_entry_test, validate_param_test, is_type_expr_test, kind_of_test,
scan_rule_do_funcs_test, rule_do_funcs_in_file_test, string_list_spec*_test 이식."""
from __future__ import annotations

import os
from typing import Any

import pytest

from tangine import (
    Context, FuncEntry, FuncKind, Param, Registry, Specs, kind_of, new_string_list_spec,
    parse_usage, StringListSpec,
)
from tangine.registry import (
    _is_go_type, _rule_do_funcs_in_source, _scan_rule_do_funcs, _snake_name,
    _validate_entry, _validate_param,
)


def reg_rule(ctx: Context, specs: Specs) -> tuple[float, Any]:
    return 1, None


def reg_bool(ctx: Context, specs: Specs) -> tuple[bool, Any]:
    return True, None


def reg_do(ctx: Context, specs: Specs) -> None:
    return None


def value_fn(ctx: Context, specs: Specs) -> tuple[Any, Exception]:
    return None, None


SRC = (
    "from tangine import Context, Specs\n"
    "def reg_rule(ctx: Context, specs: Specs) -> tuple[float, Any]:\n    return 1, None\n"
    "def reg_do(ctx: Context, specs: Specs) -> None:\n    return None\n"
)


def test_registry_check(tmp_path):
    (tmp_path / "a.py").write_text(SRC)
    full = Registry({"RegRule": FuncEntry(fn=reg_rule), "RegDo": FuncEntry(fn=reg_do)})
    full.check(str(tmp_path))
    with pytest.raises(ValueError) as ei:
        Registry({"RegRule": FuncEntry(fn=reg_rule), "RegBool": FuncEntry(fn=reg_bool, usage="x: 1")}).check(str(tmp_path))
    for msg in ["reg_do: exported rule/do func is missing", "RegBool: in Funcs but not", "RegBool: usage"]:
        assert msg in str(ei.value)
    with pytest.raises(OSError):
        full.check(str(tmp_path / "missing"))


def test_registry_validate():
    ok = Registry({
        "RegRule": FuncEntry(fn=reg_rule, usage="in:\n  a: string\n"),
        "RegBool": FuncEntry(fn=reg_bool, usage='in:\n  "*": any\n'),
        "RegDo": FuncEntry(fn=reg_do, usage="in:\n  a: string\nout:\n  a: int64\n"),
    })
    ok.validate()
    with pytest.raises(ValueError) as ei:
        Registry({"B": FuncEntry(fn=1), "A": FuncEntry(fn=reg_do)}).validate()
    msg = str(ei.value)
    assert msg.index("A:") < msg.index("B:")


def test_parse_usage():
    u = parse_usage('in:\n  list: "[]map[string]any"\n  key: string\nout:\n  total: int64\n')
    assert u.in_ == [Param("list", "[]map[string]any"), Param("key", "string")]
    assert u.out == [Param("total", "int64")]
    u = parse_usage("")
    assert u.in_ is None and u.out is None
    bad = {"in: [": "usage:", "just text": "top level", "foo: {}": "unknown key", "in:\n  A: string": "kebab"}
    for src, msg in bad.items():
        with pytest.raises(ValueError, match=msg):
            parse_usage(src)


def test_parse_usage_params():
    cases = {
        "in: [a]": "must be a map",
        "in:\n  a: [x]": "type must be a string",
        "in:\n  a: string\n  a: int64": "duplicate name",
        'in:\n  user-id: "1+2"': "not a Go type",
        'in:\n  "*": any\n  a: int64': "must be the only name",
        'in:\n  a: int64\n  "*": any': "must be the only name",
        'out:\n  "*": any': "allowed only in in:",
    }
    for src, msg in cases.items():
        with pytest.raises(ValueError) as ei:
            parse_usage(src)
        assert msg in str(ei.value), src
    u = parse_usage("in:\n  token-hash: string\n  user-id: int64\n")
    assert len(u.in_) == 2 and u.in_[1].name == "user-id"
    u = parse_usage('in:\n  "*": any\n')
    assert u.in_ == [Param("*", "any")]


def test_parse_usage_section():
    cases = {
        "in: {}\nin: {}": 'duplicate "in"',
        "out: {}\nout: {}": 'duplicate "out"',
        "in: {}\nout: {}\nx: 1": 'unknown key "x"',
        "out: 3": "must be a map",
    }
    for src, msg in cases.items():
        with pytest.raises(ValueError) as ei:
            parse_usage(src)
        assert msg in str(ei.value), src
    u = parse_usage("out:\n  a: int64\nin:\n  b: string\n")
    assert u.out[0].name == "a" and u.in_[0].name == "b"


def test_validate_entry():
    cases = [
        ("RegDo", FuncEntry(fn=reg_do, usage="out:\n  x: int64\n"), ""),
        ("ValueFn", FuncEntry(fn=value_fn), "fn must be"),
        ("Other", FuncEntry(fn=reg_do), "does not match"),
        ("RegDo", FuncEntry(fn=reg_do, usage="in:\n  Bad: string\n"), "kebab"),
        ("RegRule", FuncEntry(fn=reg_rule, usage="out:\n  x: int64\n"), "rule has no out"),
    ]
    for name, e, msg in cases:
        err = _validate_entry(name, e)
        if msg == "":
            assert err is None, err
        else:
            assert err is not None and msg in err, (name, err)


def test_validate_param():
    for p in [Param("a", "string"), Param("user-id", "int64"), Param("x2-y", "[]map[string]any"),
              Param("t", "*time.Time"), Param("*", "any")]:
        _validate_param("in", p)
    for p in [Param("userId", "string"), Param("a_b", "string"), Param("-a", "string"), Param("a-", "string"),
              Param("a", "[["), Param("a", "1"), Param("a", ""), Param("*", "1")]:
        with pytest.raises(ValueError):
            _validate_param("in", p)
    with pytest.raises(ValueError):
        _validate_param("out", Param("*", "any"))


def test_is_go_type():
    cases = {
        "int64": True, "time.Time": True, "*T": True, "[]byte": True, "[2]int": True,
        "map[string]any": True, "chan int": True, "func() error": True, "interface{}": True,
        "struct{}": True, "List[int]": True, "Pair[int, string]": True,
        "1": False, "a + b": False, "f()": False,
    }
    for src, want in cases.items():
        assert _is_go_type(src) is want, src


def test_kind_of():
    assert kind_of(reg_rule) == FuncKind.RULE
    assert kind_of(reg_bool) == FuncKind.RULE
    assert kind_of(reg_do) == FuncKind.DO
    assert kind_of(value_fn) == FuncKind.INVALID
    assert kind_of(42) == FuncKind.INVALID
    assert kind_of(None) == FuncKind.INVALID
    assert kind_of(lambda ctx, specs: None) == FuncKind.INVALID


def test_snake_name():
    for go, py in [("IsEmpty", "is_empty"), ("JSONStatus", "json_status"), ("JSON", "json"),
                   ("VerifyOTP", "verify_otp"), ("GenerateOTP", "generate_otp"), ("OgImage", "og_image")]:
        assert _snake_name(go) == py


def test_scan_rule_do_funcs(tmp_path):
    imp = "from tangine import Context, Specs\n"
    files = {
        "b.py": imp + "def b(c: Context, s: Specs) -> None:\n    return None\n",
        "a.py": imp + "def a(c: Context, s: Specs) -> tuple[bool, Any]:\n    return True, None\n",
        "test_a.py": imp + "def t(c: Context, s: Specs) -> None:\n    return None\n",
        "notes.txt": "def n(): pass",
    }
    for name, src in files.items():
        (tmp_path / name).write_text(src)
    os.mkdir(tmp_path / "sub.py")
    assert _scan_rule_do_funcs(str(tmp_path)) == ["a", "b"]
    (tmp_path / "z.py").write_text("def")
    with pytest.raises(SyntaxError):
        _scan_rule_do_funcs(str(tmp_path))
    with pytest.raises(OSError):
        _scan_rule_do_funcs(str(tmp_path / "none"))


def test_rule_do_funcs_in_source():
    src = (
        "import tangine\n"
        "V = 1\n"
        "def do(c: tangine.Context, s: tangine.Specs) -> None:\n    return None\n"
        "def _lower(c: tangine.Context, s: tangine.Specs) -> None:\n    return None\n"
        "class R:\n    def m(self, c: tangine.Context, s: tangine.Specs) -> None:\n        return None\n"
        "def other(x: int) -> None:\n    return None\n"
    )
    assert _rule_do_funcs_in_source(src, "a.py") == ["do"]


def test_string_list_spec():
    items = ["a"]
    s = new_string_list_spec("list", items)
    items[0] = "changed"
    out = s.string_list()
    out[0] = "also changed"
    assert s.string_list()[0] == "a" and s.spec_name() == "list"
    s.validate()
    assert StringListSpec().spec_name() == ""
    with pytest.raises(ValueError, match="name is empty"):
        new_string_list_spec("", []).validate()
