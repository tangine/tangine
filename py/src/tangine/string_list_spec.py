from __future__ import annotations
from typing import Protocol, runtime_checkable


@runtime_checkable
class StringLister(Protocol):
    """비교 엔진에 문자열 목록을 내놓는다."""
    def string_list(self) -> list[str]: ...


class StringListSpec:
    """이름 붙은 바뀌지 않는 문자열 목록 Spec."""

    def __init__(self, name: str = "", items: list[str] | None = None) -> None:
        self._name = name
        self._items = list(items or [])

    def spec_name(self) -> str:
        return self._name

    def validate(self) -> None:
        if self._name == "":
            raise ValueError("string list Spec name is empty")

    def string_list(self) -> list[str]:
        return list(self._items)


def new_string_list_spec(name: str, items: list[str]) -> StringListSpec:
    """호출자의 list를 붙잡지 않는 목록 Spec을 만든다."""
    return StringListSpec(name, items)
