# toulmin — TypeScript

TypeScript port of [toulmin](https://github.com/toulminhq/toulmin), the Toulmin argumentation-based rule engine. Published on npm as `toulmin`. Rules are functions. Exceptions are graph edges.

Concepts shared by every port (defeats graph, verdict, graded rules, attack force, Run) are described in the [toulmin repository README](https://github.com/toulminhq/toulmin). This README covers the TypeScript API.

## Install

```bash
npm install toulmin
```

## Quick start

```typescript
const isAuthenticated = (ctx, specs) => [ctx.get("user") != null, null]
const isIPBlocked     = (ctx, specs) => [blockedIPs.has(ctx.get("ip")), null]
const isInternalIP    = (ctx, specs) => [ctx.get("ip")?.startsWith("10."), null]
const isRateLimited   = (ctx, specs) => [/* ... */]
const isPremiumUser   = (ctx, specs) => [/* ... */]
const isIncidentMode  = (ctx, specs) => [/* ... */]

const g = new Graph("api:access")
const auth    = g.rule(isAuthenticated)
const blocked = g.counter(isIPBlocked)
const exempt  = g.except(isInternalIP)
blocked.attacks(auth)
exempt.attacks(blocked)

const limited  = g.counter(isRateLimited)    // Tuesday: rate limiting
limited.attacks(auth)
const premium  = g.except(isPremiumUser)     // Wednesday: premium bypass
premium.attacks(limited)
const incident = g.counter(isIncidentMode)   // Thursday: incident override
incident.attacks(premium)

const [verdict, evidence] = g.evaluate(newContext())
// verdict > 0: allow
```

## Judgment records

Each graph represents one claim. `evaluate(ctx, opt)` returns `[verdict, evidence]` and `evaluateTrace(ctx, opt)` adds the trace as a third tuple item. An inactive claim returns -1 and its evidence. Each success publishes `{ verdict, results }` under the graph name in `ctx.get("judgments")`. The single detail row in `results` includes the trace when requested. Errors throw and leave the previous record intact. `run` has a separate execution API.

`MapContext` ignores direct writes to `judgments` and output specs reject that path. Records and result arrays are read-only. Evidence objects and specs retain their original references. Custom contexts must accept the engine’s `set("judgments", records)` call.

## Rule functions

```typescript
// number v in [-1, +1], or boolean (true → +1, false → -1)
const fn: RuleFunc = (ctx, specs) => [number | boolean, unknown]
```

- `ctx` = context with get/set for per-request facts (user, IP, context)
- `specs` = fixed criteria at graph declaration via `.with()` (threshold, role name, config)
- Returns `[judgment, evidence]`. Evidence is any domain-specific type.

```typescript
const isInRole: RuleFunc = (ctx, specs) => {
    const user = ctx.get("user")
    if (!user) return [false, null]
    const role = (specs[0] as RoleSpec).role
    return [user.role === role, user.role]
}
```

A return value that is neither a number nor a boolean (`undefined`) is an error, not "false".

## Graded rules, exceptions, and attack force

| | TypeScript |
|---|---|
| graded rule | `[number, unknown]` |
| attack force | `attacks(t, f)` |
| applicability | `EvalResult.applicability` |
| rule's own v | `TraceEntry.ruleVerdict` |
| invalid force / qualifier | throws |
| invalid rule verdict | error |

`supersedes(target)` is the crisp override. The semantics are in the [toulmin index](https://github.com/toulminhq/toulmin#graded-rules-exceptions-and-attack-force).

## API

| | TypeScript |
|---|---|
| graph | `new Graph("name")` |
| rule / counter / except | `g.rule(fn)`, `g.counter(fn)`, `g.except(fn)` |
| attack | `r.attacks(t)`, `r.attacks(t, f)` |
| crisp override | `r.supersedes(t)` |
| spec / qualifier | `r.with(spec)`, `r.qualifier(q)` |
| node handler / execution composition | `r.runOn(h)`, `r.run(sub)` |
| evaluate / run | `g.evaluate(ctx, opt)`, `g.run(ctx, opt)` |
| context | `newContext()` |
| expectations | `verdictAbove(v)`, `verdictAtMost(v)`, `verdictBetween(lo, hi)`, `noResult` |

`EvalOption` takes `method`, `alpha`, `n`, `trace` and `duration`. A `NodeHandler` is `(self: TraceEntry, t: Trace) => void`; `t` exposes `all()`, `get(name)` and `ctx()`.

### Rebuttal cycles

The default `EvalMethod.Matrix` requires a DAG. Pass `{ method: EvalMethod.Recursive, alpha: 1.5, n: 2 }` to `evaluate` or `run` to allow self-attacks and mutual rebuttals. All nodes must reach one terminal general rule outside every cycle through attack edges.

Both modes compute the rebuttal sum as `Σ(force × ((verdict + 1) / 2)^n) / alpha`. Each option defaults to 1 when omitted or zero. Negative and nonfinite values are invalid. Exception gates are unaffected.

Internal attack scores start at zero. Each cyclic component updates synchronously until the maximum absolute verdict change reaches 1e-12 or less. Failure to converge within 4,096 rounds throws before that graph dispatches handlers. Cycles involving exceptions, supersede cycles and execution cycles remain invalid.

There is no table-driven test runner: `TestCase` and the expectation helpers are exported, and the loop over the cases is yours to write.

## Build and test

```bash
npm run build   # tsc
npm test        # vitest run
```

## Name

This project implements the argumentation model of the philosopher Stephen Toulmin (1922–2009) and takes its name from that model. It is an independent project. It is not affiliated with, endorsed by, or sponsored by Stephen Toulmin, his estate, or any institution associated with him.

## License

MIT — see [`LICENSE`](LICENSE) and [`NOTICE`](NOTICE).
