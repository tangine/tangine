# toulmin — Python

Python port of [toulmin](https://github.com/toulminhq/toulmin), the Toulmin argumentation-based rule engine. Packaged as `toulmin`. Rules are functions. Exceptions are graph edges.

Concepts shared by every port (defeats graph, verdict, graded rules, attack force, Run) are described in the [toulmin repository README](https://github.com/toulminhq/toulmin). This README covers the Python API.

## Install

```bash
pip install toulmin          # planned
```

## Quick start

```python
g = Graph("api:access")
auth    = g.rule(is_authenticated)
blocked = g.counter(is_ip_blocked)
exempt  = g.except_(is_internal_ip)
blocked.attacks(auth)
exempt.attacks(blocked)

verdict, evidence = g.evaluate(MapContext())
```

Each graph needs one terminal general claim. evaluate returns (-1, evidence) for inactive claims. evaluate_trace adds a third return value containing trace entries. Successful evaluations store verdict and a single claim detail in results under ctx.get("judgments")[graph_name]. Invalid wiring raises before rule execution.

## Rule functions

```python
# float v in [-1, +1], or bool (True → +1, False → -1)
def fn(ctx: Context, specs: list[Spec]) -> tuple[float | bool, Any]: ...
```

- `ctx` = context with get/set for per-request facts (user, IP, context)
- `specs` = fixed criteria at graph declaration via `.with_spec()` (threshold, role name, config)
- Returns `(judgment, evidence)`. Evidence is any domain-specific type.

A return value that is neither a number nor a bool (`None`) is an error, not "false".

## Graded rules, exceptions, and attack force

| | Python |
|---|---|
| graded rule | `(float, Any)` |
| attack force | `attacks(t, force=f)` |
| applicability | `EvalResult.applicability` |
| rule's own v | `TraceEntry.rule_verdict` |
| invalid force / qualifier | `ValueError` |
| invalid rule verdict | `RuntimeError` |

`supersedes(target)` is the crisp override. The semantics are in the [toulmin index](https://github.com/toulminhq/toulmin#graded-rules-exceptions-and-attack-force).

## API

| | Python |
|---|---|
| graph | `Graph("name")` |
| rule / counter / except | `g.rule(fn)`, `g.counter(fn)`, `g.except_(fn)` |
| attack | `r.attacks(t)`, `r.attacks(t, force=f)` |
| crisp override | `r.supersedes(t)` |
| spec / qualifier | `r.with_spec(spec)`, `r.qualifier(q)` |
| node handler / execution composition | `r.run_on(h)`, `r.run(sub)` |
| evaluate / run | `g.evaluate(ctx, opt)`, `g.run(ctx, opt)` |
| context | `MapContext()` |
| expectations | `verdict_above(v)`, `verdict_at_most(v)`, `verdict_between(lo, hi)`, `no_result` |
| function inputs / output | `InSpec`, `OutSpec`, `CtxRef`, `Specs.get/set/find`, `arg(ctx, specs, name, typ)`, `opt_arg(...)` |
| function registry | `Registry({name: FuncEntry(fn, usage)})`, `.validate()`, `.check(dir)`, `parse_usage`, `kind_of`, `WILDCARD_NAME` |

`EvalOption` takes `method`, `trace`, `duration`, `alpha` and `n`. A `NodeHandler` is called as `h(self, t)` with the node's `TraceEntry` and a `Trace`; `t` exposes `all()`, `get(name)` and `ctx()`.

MATRIX rejects cycles by default. Select RECURSIVE for self-attacks and mutual rebuttals in evaluate and run. Both methods accept alpha and n. Omitted or zero values each mean 1. Negative and nonfinite values fail validation.

For normalized attacker strength h = (verdict + 1) / 2 the denominator is 1 + Σ(F × hⁿ) / alpha. Exception gates are unchanged. Cycles through exceptions, priority cycles and execution cycles remain invalid.

Only cyclic strongly connected components iterate synchronously from zero strength. The maximum verdict change must reach 1e-12 or less within 4096 rounds or evaluation raises RuntimeError. All cycles must reach the single terminal general rule outside the cycle.

```python
from toulmin import EvalMethod, EvalOption

opt = EvalOption(method=EvalMethod.RECURSIVE, alpha=1.5, n=2, trace=True)
verdict, evidence, trace = g.evaluate_trace(MapContext(), opt)
```


There is no table-driven test runner: `TestCase` and the expectation helpers are exported, and the loop over the cases is yours to write.

## Tensor evaluation (optional)

`evaluate_tensor` computes the same verdicts for a whole graph at once with PyTorch (`pip install toulmin[torch]`; `import toulmin` does not need torch). Nodes are in topological order; `f_counter[..., i, j]` and `f_except[..., i, j]` hold the force of attacker `j < i` on target `i` (anything on or above the diagonal is an error). Leading batch dimensions broadcast, and the result is differentiable.

```python
from toulmin import evaluate_tensor
verdict, applicability = evaluate_tensor(v, q, f_counter, f_except)  # v [..., N], q [N], f_* [..., N, N]
```

Each attacker contributes its final verdict, as in `Graph.evaluate` (exact, no approximation). `by_level=True` evaluates independent nodes together with the same values. Strict, `supersedes`, trace and `run` are not covered.

## Name

This project implements the argumentation model of the philosopher Stephen Toulmin (1922–2009) and takes its name from that model. It is an independent project. It is not affiliated with, endorsed by, or sponsored by Stephen Toulmin, his estate, or any institution associated with him.

## License

MIT — see [`LICENSE`](LICENSE) and [`NOTICE`](NOTICE).

## Quantified rules

Use `g.rule(check).all("files", "file")` for the minimum and `g.except_(blocked).any("files", "file").attacks(valid)` for the maximum. Empty lists give +1 and −1 respectively. The item context reads parent values and keeps local writes. Item results appear in input order in the evidence.

## Judgment records

A successful graph evaluation records the latest result under
`judgments[graph name]` in the supplied context. The read-only record contains
`verdict` (the claim verdict) and `results` (one detail record
with claim evidence and any requested trace). Failed evaluations
preserve the last successful record. Execution via `Run` is separate. Evidence
payloads remain host-owned and should be treated as immutable.
