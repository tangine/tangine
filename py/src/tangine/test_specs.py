"""Go arg_test, opt_arg_test, cast_arg_test, specs_*_test, in_spec_*_test,
out_spec_validate_test, read_path_test, read_ref_test, write_path_test,
validate_path_test, resolve_*_test, step_into_test, struct_field_test 이식."""
from dataclasses import dataclass

import pytest

from tangine import CtxRef, InSpec, MapContext, OutSpec, Specs, arg, opt_arg
from tangine.specs import (
    _cast_arg, _input, _read_path, _read_ref, _resolve_map, _resolve_refs,
    _resolve_slice, _step_into, _validate_path, _write_path,
)


@dataclass
class SpecHolder:
    UserID: str = ""
    _hidden: str = ""


def ref(*p):
    return CtxRef(path=list(p))


def test_arg():
    ctx = MapContext()
    ctx.set("user", {"id": 7, "nick": None})
    ctx.set("null", None)
    specs = Specs([
        InSpec(name="code", value=403),
        InSpec(name="id", path=["user", "id"]),
        InSpec(name="gone", path=["user", "none"]),
        InSpec(name="null-path", path=["null"]),
        InSpec(name="null-field", path=["user", "nick"]),
        InSpec(name="null-lit"),
        InSpec(name="top-ref", value=ref("none")),
        InSpec(name="top-ref-nil", value=ref("user", "nick")),
        InSpec(name="map-ref", value={"a": ref("user", "id"), "b": ref("x", "y")}),
        InSpec(name="slice-ref", value=[ref("user", "id"), {"c": ref("z")}]),
        InSpec(name="ok-ref", value={"a": ref("user", "id"), "n": ref("user", "nick")}),
    ])
    assert arg(ctx, specs, "code", int) == 403
    assert arg(ctx, specs, "id", int) == 7
    v = arg(ctx, specs, "ok-ref", dict)
    assert v["a"] == 7 and v["n"] is None
    cases = [
        ("none", 'missing input "none"'),
        ("gone", 'missing input "gone": path user.none absent'),
        ("null-path", 'input "null-path": nil value'),
        ("null-field", 'input "null-field": nil value'),
        ("null-lit", 'input "null-lit": nil value'),
        ("top-ref", 'input "top-ref": unresolved ref none'),
        ("top-ref-nil", 'input "top-ref-nil": nil value'),
        ("map-ref", 'input "map-ref": unresolved ref x.y'),
        ("slice-ref", 'input "slice-ref": unresolved ref z'),
        ("code", 'input "code": want str, got int'),
    ]
    for name, want in cases:
        with pytest.raises((ValueError, TypeError), match=None) as ei:
            arg(ctx, specs, name, str)
        assert want in str(ei.value), name
    multi = Specs([InSpec(name="m", value={"b": ref("q"), "a": ref("p")})])
    with pytest.raises(ValueError, match="unresolved ref p, q"):
        arg(ctx, multi, "m")


def test_arg_bool_is_not_int():
    ctx = MapContext()
    with pytest.raises(TypeError):
        arg(ctx, Specs([InSpec(name="n", value=True)]), "n", int)
    assert arg(ctx, Specs([InSpec(name="n", value=True)]), "n", bool) is True


def test_opt_arg():
    ctx = MapContext()
    ctx.set("user", {"id": 7, "nick": None})
    specs = Specs([
        InSpec(name="ttl", value=60),
        InSpec(name="gone", path=["user", "none"]),
        InSpec(name="null-field", path=["user", "nick"]),
        InSpec(name="null-lit"),
        InSpec(name="top-ref", value=ref("none")),
        InSpec(name="map-ref", value={"a": ref("user", "id"), "b": ref("x")}),
        InSpec(name="slice-ref", value=[ref("user", "id"), ref("x")]),
    ])
    assert opt_arg(ctx, specs, "ttl", int) == 60
    for name in ["none", "gone", "null-field", "null-lit", "top-ref"]:
        assert opt_arg(ctx, specs, name, int) == 0, name
    v = opt_arg(ctx, specs, "map-ref", dict)
    assert v["a"] == 7 and v["b"] is None
    v = opt_arg(ctx, specs, "slice-ref", list)
    assert v[0] == 7 and v[1] is None
    with pytest.raises(TypeError):
        opt_arg(ctx, specs, "ttl", str)


def test_cast_arg():
    assert _cast_arg("a", None, str) == ""
    assert _cast_arg("a", "x", str) == "x"
    with pytest.raises(TypeError):
        _cast_arg("a", 1, str)


def test_specs_get():
    ctx = MapContext()
    ctx.set("exam-list", [1])
    specs = Specs([OutSpec(name="list", path=["x"]), InSpec(name="key", value="money"),
                   InSpec(name="list", path=["exam-list"])])
    assert specs.get(ctx, "key") == ("money", True)
    v, ok = specs.get(ctx, "list")
    assert ok and len(v) == 1
    nested = Specs([InSpec(name="opts", value={"ids": [CtxRef(path=["exam-list"])]})])
    v, ok = nested.get(ctx, "opts")
    assert ok and len(v["ids"][0]) == 1
    _, ok = Specs([InSpec(name="r", value=CtxRef(path=["none"]))]).get(ctx, "r")
    assert not ok
    v, ok = Specs([InSpec(name="r", value=[CtxRef(path=["none"])])]).get(ctx, "r")
    assert ok and v[0] is None
    assert not specs.get(ctx, "none")[1]


def test_specs_set():
    ctx = MapContext()
    specs = Specs([InSpec(name="total", path=["in"]), OutSpec(name="total", path=["sum"]), OutSpec(name="bad")])
    specs.set(ctx, "total", 3)
    assert ctx.get("sum") == 3
    assert ctx.get("in", "absent") == "absent"
    specs.set(ctx, "none", 1)  # 선언 안 한 출력은 아무것도 안 한다
    with pytest.raises(ValueError):
        specs.set(ctx, "bad", 1)


def test_specs_find():
    specs = Specs([InSpec(name="a"), OutSpec(name="a", path=["x"])])
    assert specs.find("out:a") is specs[1]
    assert specs.find("none") is None


def test_specs_input():
    specs = [OutSpec(name="a"), InSpec(name="b"), InSpec(name="a", value=1)]
    inp = _input(specs, "a")
    assert inp is not None and inp.value == 1
    assert _input(specs, "none") is None


def test_in_spec_resolve():
    ctx = MapContext()
    ctx.set("k", "v")
    assert InSpec(name="a", path=["k"])._resolve(ctx) == ("v", True, [])
    assert not InSpec(name="a", path=["none"])._resolve(ctx)[1]
    v, ok, miss = InSpec(name="a", value=[CtxRef(path=["k"])])._resolve(ctx)
    assert ok and v[0] == "v" and miss == []
    v, ok, miss = InSpec(name="a", value=CtxRef(path=["none", "x"]))._resolve(ctx)
    assert not ok and v is None and miss == ["none.x"]
    v, ok, miss = InSpec(name="a", value=[CtxRef(path=["none"])])._resolve(ctx)
    assert ok and v[0] is None and miss == ["none"]


def test_in_spec_spec_name_and_validate():
    assert InSpec(name="a").spec_name() == "in:a"
    for s in [InSpec(name="a", value="x"), InSpec(name="a", path=["k"]), InSpec(name="a", path=["k", "j"])]:
        s.validate()
    for s in [InSpec(), InSpec(name="a", path=["a", "b", "c"]), InSpec(name="a", path=[""])]:
        with pytest.raises(ValueError):
            s.validate()


def test_out_spec_spec_name_and_validate():
    assert OutSpec(name="a").spec_name() == "out:a"
    OutSpec(name="a", path=["a", "b"]).validate()
    with pytest.raises(ValueError):
        OutSpec(path=["a"]).validate()
    with pytest.raises(ValueError):
        OutSpec(name="a").validate()


def test_read_path():
    ctx = MapContext()
    ctx.set("user", {"user-id": 7})
    v, ok = _read_path(ctx, ["user"])
    assert ok and v is not None
    assert not _read_path(ctx, ["none", "x"])[1]
    assert _read_path(ctx, ["user", "user-id"]) == (7, True)


def test_read_ref():
    ctx = MapContext()
    ctx.set("user", {"profile": SpecHolder(UserID="u7")})
    assert not _read_ref(ctx, [])[1]
    assert _read_ref(ctx, ["user", "profile", "UserID"]) == ("u7", True)
    assert not _read_ref(ctx, ["none", "x"])[1]
    assert not _read_ref(ctx, ["user", "none", "x"])[1]


def test_write_path():
    ctx = MapContext()
    _write_path(ctx, ["a"], 1)
    _write_path(ctx, ["user", "token"], "t")
    old = ctx.get("user")
    _write_path(ctx, ["user", "id"], 1)
    m = ctx.get("user")
    assert m["token"] == "t" and m["id"] == 1 and len(old) == 1
    with pytest.raises(ValueError):
        _write_path(ctx, ["a", "b"], 2)


def test_validate_path():
    _validate_path("in", "a", ["x"])
    _validate_path("in", "a", ["x", "y"])
    for p in [[], ["x", "y", "z"], ["x", ""]]:
        with pytest.raises(ValueError):
            _validate_path("in", "a", p)


def test_resolve_map():
    ctx = MapContext()
    miss = []
    ctx.set("a", "A")
    plain = {"x": 1}
    v, changed = _resolve_map(ctx, plain, miss)
    assert not changed and v is plain
    v, changed = _resolve_map(ctx, {"x": 1, "r": CtxRef(path=["a"]), "y": "y"}, miss)
    assert changed and v == {"x": 1, "r": "A", "y": "y"}


def test_resolve_refs():
    ctx = MapContext()
    ctx.set("user", {"id": 7})
    miss = []
    assert _resolve_refs(ctx, CtxRef(path=["user", "id"]), miss) == (7, True)
    v, changed = _resolve_refs(ctx, CtxRef(path=["none"]), miss)
    assert changed and v is None and miss == ["none"]
    inp = {"opts": {"user-id": CtxRef(path=["user", "id"])}, "list": [1, CtxRef(path=["user", "id"])]}
    v, changed = _resolve_refs(ctx, inp, miss)
    assert changed and v == {"opts": {"user-id": 7}, "list": [1, 7]} and len(miss) == 1
    assert isinstance(inp["opts"]["user-id"], CtxRef)
    assert _resolve_refs(ctx, "money", miss) == ("money", False)


def test_resolve_slice():
    ctx = MapContext()
    miss = []
    ctx.set("a", "A")
    plain = [1, 2]
    v, changed = _resolve_slice(ctx, plain, miss)
    assert not changed and v is plain
    inp = [1, CtxRef(path=["a"]), 3]
    v, changed = _resolve_slice(ctx, inp, miss)
    assert changed and v == [1, "A", 3]
    assert isinstance(inp[1], CtxRef)


def test_step_into():
    h = SpecHolder(UserID="u1")
    cases = [
        ({"a": 1}, "a", 1, True),
        ({}, "a", None, False),
        (h, "UserID", "u1", True),
        (h, "userid", "u1", True),
        (None, "UserID", None, False),
        (42, "x", None, False),
        (h, "missing", None, False),
        (h, "_hidden", None, False),
    ]
    for cur, step, want, ok in cases:
        assert _step_into(cur, step) == (want, ok), (cur, step)
