from dataclasses import replace
from typing import Any


def _snapshot(rows):
    # Detach the trace entries too. Evidence objects retain their host identity.
    return [replace(row, trace=[replace(entry) for entry in row.trace]) for row in rows]


class MapContext:
    def __init__(self, parent=None) -> None:
        self._parent = parent
        self._judgments = {}
        self._data: dict[str, Any] = {}

    def get(self, key: str, default: Any = None) -> Any:
        """key의 값. 없으면 default(dict.get처럼). 없는 키와 None 값을 가를 때 쓴다."""
        if key == "judgments" and self._judgments:
            return {name: {"verdict": v, "results": _snapshot(rows)}
                    for name, (v, rows) in self._judgments.items()}
        if key not in self._data and self._parent is not None:
            return self._parent.get(key, default)
        return self._data.get(key, default)

    def set(self, key: str, value: Any) -> None:
        if key == "judgments":
            raise ValueError("judgments is read-only")
        self._data[key] = value

    def _store_judgment(self, name, verdict, results):
        self._judgments[name] = verdict, _snapshot(results)
