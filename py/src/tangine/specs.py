"""do/rule 입력·출력 Spec과 읽기·쓰기 함수 (Go in_spec.go, out_spec.go, ctx_ref.go,
specs_get.go, specs_set.go, arg.go, opt_arg.go 등에 대응)."""
from __future__ import annotations

from dataclasses import dataclass, field, fields, is_dataclass
from typing import Any, Iterable

from tangine.types import Context

_ABSENT = object()


def _ctx_get(ctx: Context, key: str) -> tuple[Any, bool]:
    """ctx[key]와 있는지 여부. Go Context.Get의 (any, bool)에 대응한다.

    get(key, default)를 받는 Context(MapContext, dict 꼴)는 없는 키와 None을
    구별한다. get(key)만 받는 Context는 None을 없는 키로 본다.
    """
    try:
        v = ctx.get(key, _ABSENT)
    except TypeError:
        v = ctx.get(key)
        return v, v is not None
    if v is _ABSENT:
        return None, False
    return v, True


@dataclass
class CtxRef:
    """InSpec 값 안 어디에나(맨 위, dict 값, list 원소) 둘 수 있는 ctx 참조.

    읽는 순간(Specs.get, arg, opt_arg) 현재 ctx의 path 값으로 바뀐다.
    InSpec의 value 자체는 고치지 않는다.
    """
    path: list[str] = field(default_factory=list)


@dataclass
class InSpec:
    """do/rule 입력 하나: ctx 경로(1–2단계) 또는 리터럴 값."""
    name: str = ""
    path: list[str] = field(default_factory=list)
    value: Any = None

    def spec_name(self) -> str:
        return "in:" + self.name

    def validate(self) -> None:
        if self.name == "":
            raise ValueError("in spec: name is empty")
        if not self.path:
            return
        _validate_path("in", self.name, self.path)

    def _resolve(self, ctx: Context) -> tuple[Any, bool, list[str]]:
        """이 입력의 현재 값. Go InSpec.resolve와 같다."""
        if self.path:
            v, ok = _read_path(ctx, self.path)
            return v, ok, []
        missing: list[str] = []
        v, _ = _resolve_refs(ctx, self.value, missing)
        is_ref = isinstance(self.value, CtxRef)
        return v, (not is_ref) or not missing, missing


@dataclass
class OutSpec:
    """do 출력 하나: 이름과 써 넣을 ctx 경로(1–2단계)."""
    name: str = ""
    path: list[str] = field(default_factory=list)

    def spec_name(self) -> str:
        return "out:" + self.name

    def validate(self) -> None:
        if self.name == "":
            raise ValueError("out spec: name is empty")
        _validate_path("out", self.name, self.path)


class Specs(list):
    """규칙에 붙은 Spec 모음(Go Specs). 엔진은 rule 함수에 이 형으로 넘긴다."""

    def find(self, name: str) -> Any:
        for sp in self:
            if sp.spec_name() == name:
                return sp
        return None

    def get(self, ctx: Context, name: str) -> tuple[Any, bool]:
        """이름 name인 입력을 읽는다. Go Specs.Get과 같다: (값, 있는지)."""
        inp = _input(self, name)
        if inp is None:
            return None, False
        v, ok, _ = inp._resolve(ctx)
        return v, ok

    def set(self, ctx: Context, name: str, v: Any) -> None:
        """이름 name인 OutSpec의 ctx 경로에 v를 쓴다. OutSpec이 없으면 아무것도 안 한다."""
        for sp in self:
            if not isinstance(sp, OutSpec) or sp.name != name:
                continue
            sp.validate()
            _write_path(ctx, sp.path, v)
            return


def _input(specs: Iterable[Any], name: str) -> InSpec | None:
    for sp in specs:
        if isinstance(sp, InSpec) and sp.name == name:
            return sp
    return None


def _type_name(t: Any) -> str:
    if isinstance(t, tuple):
        return " | ".join(_type_name(x) for x in t)
    return getattr(t, "__name__", str(t))


def _zero(typ: Any) -> Any:
    if typ in (str, int, float, bool, bytes, list, dict):
        return typ()
    return None


def _cast_arg(name: str, v: Any, typ: Any) -> Any:
    """v가 typ인지 확인한다. None은 typ의 영값. bool은 int로 받지 않는다(Go int64와 같게)."""
    if v is None:
        return _zero(typ)
    if typ is object or typ is Any:
        return v
    types = typ if isinstance(typ, tuple) else (typ,)
    ok = isinstance(v, types)
    if ok and isinstance(v, bool) and bool not in types:
        ok = False
    if not ok:
        raise TypeError(
            f'tangine: input "{name}": want {_type_name(typ)}, got {type(v).__name__}'
        )
    return v


def arg(ctx: Context, specs: Iterable[Any], name: str, typ: Any = object) -> Any:
    """필수 입력 name을 typ으로 읽는다(Go Arg[T]).

    입력이 없거나 경로가 없으면, 값 안의 CtxRef가 풀리지 않으면, 값이 None이면
    ValueError, typ이 아니면 TypeError. 숫자 리터럴은 int로 온다.
    """
    inp = _input(specs, name)
    if inp is None:
        raise ValueError(f'tangine: missing input "{name}"')
    v, ok, missing = inp._resolve(ctx)
    if missing:
        raise ValueError(
            f'tangine: input "{name}": unresolved ref {", ".join(sorted(missing))}'
        )
    if not ok:
        raise ValueError(
            f'tangine: missing input "{name}": path {".".join(inp.path)} absent'
        )
    if v is None:
        raise ValueError(f'tangine: input "{name}": nil value')
    return _cast_arg(name, v, typ)


def opt_arg(ctx: Context, specs: Iterable[Any], name: str, typ: Any = object) -> Any:
    """선택 입력 name을 typ으로 읽는다(Go OptArg[T]). 없거나 None이면 typ의 영값."""
    v, ok = Specs.get(specs, ctx, name)  # type: ignore[arg-type]
    if not ok:
        return _zero(typ)
    return _cast_arg(name, v, typ)


def _validate_path(kind: str, name: str, path: list[str]) -> None:
    if kind == "out" and path and path[0] == "judgments":
        raise ValueError("judgments is read-only")
    if len(path) < 1 or len(path) > 2:
        raise ValueError(
            f'{kind} spec "{name}": path must have 1 or 2 steps, got {len(path)}'
        )
    for step in path:
        if step == "":
            raise ValueError(f'{kind} spec "{name}": empty path step')


def _read_path(ctx: Context, path: list[str]) -> tuple[Any, bool]:
    v, ok = _ctx_get(ctx, path[0])
    if not ok or len(path) == 1:
        return v, ok
    return _step_into(v, path[1])


def _read_ref(ctx: Context, path: list[str]) -> tuple[Any, bool]:
    if not path:
        return None, False
    v, ok = _ctx_get(ctx, path[0])
    for step in path[1:]:
        if not ok:
            return None, False
        v, ok = _step_into(v, step)
    return v, ok


def _write_path(ctx: Context, path: list[str], v: Any) -> None:
    if len(path) == 1:
        ctx.set(path[0], v)
        return
    cur, _ = _ctx_get(ctx, path[0])
    if cur is None:
        ctx.set(path[0], {path[1]: v})
        return
    if isinstance(cur, dict):
        nxt = dict(cur)
        nxt[path[1]] = v
        ctx.set(path[0], nxt)
        return
    raise ValueError(
        f'tangine: cannot write {path[0]}["{path[1]}"]: ctx["{path[0]}"] is '
        f"{type(cur).__name__}, not dict"
    )


def _public_fields(cur: Any) -> list[str]:
    if is_dataclass(cur) and not isinstance(cur, type):
        names = [f.name for f in fields(cur)]
    else:
        names = list(getattr(cur, "__dict__", {}).keys())
    return [n for n in names if not n.startswith("_")]


def _step_into(cur: Any, step: str) -> tuple[Any, bool]:
    """dict는 키로, 객체는 공개 속성(정확한 이름 먼저, 다음 대소문자 무시)으로 한 단계 들어간다."""
    if isinstance(cur, dict):
        if step in cur:
            return cur[step], True
        return None, False
    if cur is None or isinstance(cur, (str, int, float, bool, bytes, list, tuple)):
        return None, False
    names = _public_fields(cur)
    if step in names:
        return getattr(cur, step), True
    low = step.lower()
    for n in names:
        if n.lower() == low:
            return getattr(cur, n), True
    return None, False


def _resolve_refs(ctx: Context, v: Any, missing: list[str]) -> tuple[Any, bool]:
    if isinstance(v, CtxRef):
        r, ok = _read_ref(ctx, v.path)
        if not ok:
            missing.append(".".join(v.path))
            r = None
        return r, True
    if isinstance(v, dict):
        return _resolve_map(ctx, v, missing)
    if isinstance(v, list):
        return _resolve_slice(ctx, v, missing)
    return v, False


def _resolve_map(ctx: Context, m: dict, missing: list[str]) -> tuple[Any, bool]:
    out: dict | None = None
    for k, e in m.items():
        r, changed = _resolve_refs(ctx, e, missing)
        if changed:
            if out is None:
                out = {}
            out[k] = r
    if out is None:
        return m, False
    return {k: (out[k] if k in out else e) for k, e in m.items()}, True


def _resolve_slice(ctx: Context, s: list, missing: list[str]) -> tuple[Any, bool]:
    out: list | None = None
    for i, e in enumerate(s):
        r, changed = _resolve_refs(ctx, e, missing)
        if changed and out is None:
            out = list(s)
        if out is not None:
            out[i] = r
    if out is None:
        return s, False
    return out, True
