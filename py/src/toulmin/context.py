from dataclasses import replace
from typing import Any


class MapContext:
    def __init__(self, parent=None) -> None:
        self._parent = parent
        self._judgments = {}
        self._data: dict[str, Any] = {}

    def get(self, key: str, default: Any = None) -> Any:
        """key의 값. 없으면 default(dict.get처럼). 없는 키와 None 값을 가를 때 쓴다."""
        if key == "judgments" and self._judgments:
            return {name: {"verdict": v, "results": [replace(row, trace=list(row.trace)) for row in rows]}
                    for name, (v, rows) in self._judgments.items()}
        if key not in self._data and self._parent is not None:
            return self._parent.get(key, default)
        return self._data.get(key, default)

    def set(self, key: str, value: Any) -> None:
        if key == "judgments":
            raise ValueError("judgments is read-only")
        self._data[key] = value

    def _store_judgment(self, name, verdict, results):
        self._judgments[name] = verdict, [replace(row, trace=list(row.trace)) for row in results]
