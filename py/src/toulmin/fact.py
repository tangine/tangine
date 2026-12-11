from __future__ import annotations
from dataclasses import dataclass
from typing import Any


@dataclass
class Fact:
    """rule 증거(evidence)의 선택 관례: 어디서, 기대값, 실제값. 엔진은 해석하지 않는다."""
    where: Any = None
    expected: Any = None
    actual: Any = None
