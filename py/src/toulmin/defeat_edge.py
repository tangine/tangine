from dataclasses import dataclass


@dataclass
class DefeatEdge:
    from_: str
    to: str
    force: float = 1.0  # 공격 강도 F ∈ [0, 1]
    source_index: int = -1
    target_index: int = -1
    support: bool = False
    rates: tuple[float, float, float, float] | None = None
