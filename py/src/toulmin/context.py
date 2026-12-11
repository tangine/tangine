from typing import Any


class MapContext:
    def __init__(self) -> None:
        self._data: dict[str, Any] = {}

    def get(self, key: str, default: Any = None) -> Any:
        """key의 값. 없으면 default(dict.get처럼). 없는 키와 None 값을 가를 때 쓴다."""
        return self._data.get(key, default)

    def set(self, key: str, value: Any) -> None:
        self._data[key] = value
