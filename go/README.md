# toulmin — Go

Go port of [toulmin](https://github.com/toulminhq/toulmin), the Toulmin argumentation-based rule engine, and its reference implementation. Rules are Go functions. Exceptions are graph edges.

Concepts shared by every port (defeats graph, verdict, graded rules, attack force, Level, Run) are described in the [toulmin repository README](https://github.com/toulminhq/toulmin). This README covers the Go API.

- [`MANUAL.md`](MANUAL.md) — manual for AI agents
- [`pkg/README.md`](pkg/README.md), [`pkg/toulmin/README.md`](pkg/toulmin/README.md) — package reference

## Install

```bash
go get github.com/toulminhq/toulmin/go/pkg/toulmin
```

## Quick start

```go
g := toulmin.NewGraph("api:access")
auth    := g.Rule(isAuthenticated)
blocked := g.Counter(isIPBlocked)
exempt  := g.Except(isInternalIP)
blocked.Attacks(auth)
exempt.Attacks(blocked)

results, _ := g.Evaluate(ctx)
```

A rule function:

```go
func fn(ctx Context, backing Backing) (float64, any) // v in [-1, +1]; the (bool, any) form is deprecated, removed in the next cleanup
```

## Evaluation Options

```go
ctx := toulmin.NewContext()
ctx.Set("req", req)
results, _ := g.Evaluate(ctx)                                                         // default (matrix)
results, _ = g.Evaluate(ctx, toulmin.EvalOption{Trace: true})                          // with trace
results, _ = g.Evaluate(ctx, toulmin.EvalOption{Duration: true})                       // with duration (trace auto-enabled)
```

`EvalOption` controls evaluation behavior: `Method` (Matrix/Recursive (planned)), `Trace` (collect TraceEntry), `Duration` (measure per-rule execution time).

## Spec

Spec values must implement the `Spec` interface:

```go
type Spec interface {
    SpecName() string
    Validate() error
}
```

Same function + different spec = different rule. Reuse without closure factories:

```go
g := toulmin.NewGraph("access")
admin  := g.Rule(isInRole).With(&RoleSpec{Role: "admin"})
editor := g.Rule(isInRole).With(&RoleSpec{Role: "editor"}).Qualifier(0.8)
```

`nil` backing means the rule needs no judgment criteria. Func fields in Spec structs are forbidden — `Validate()` rejects them.

## Trace

`EvalOption{Trace: true}` tracks each rule's judgment basis:

```go
ctx := toulmin.NewContext()
results, _ := g.Evaluate(ctx, toulmin.EvalOption{Trace: true})
for _, t := range results[0].Trace {
    fmt.Printf("%s role=%s activated=%v level=%v excluded=%v evidence=%v\n",
        t.Name, t.Role, t.Activated, t.Level, t.Excluded, t.Evidence)
}
```

`Excluded` marks a node crisply superseded out of the tally; `Level` is its crisp reporting level (above). `Evidence` is the rule function's second return value — return a `Fact{Where, Expected, Actual}` for a located, quantified violation and recover it downstream via `t.Evidence.(toulmin.Fact)`.

Moderation logs, audit trails, debugging — built into the engine, no extra logging.

## Run

`Evaluate` judges and returns — pure and idempotent. `Run` judges first, **then acts**: it
does a full pass, then fires one handler per **Active** node. A node is Active when its rule
applied **and** prevailed (`activated && verdict > 0`) — that is the only event. To inspect
any other node's outcome, read the returned `trace`: `verdict > 0` prevailed, `verdict <= 0`
defeated, `activated == false` did not apply.

```go
g.Rule(isAuthenticated).
    RunOn(func(self toulmin.TraceEntry, t toulmin.Trace) error {
        return audit(self)                  // self = this handler's own node (ran and prevailed)
    })

results, trace, err := g.Run(ctx)  // []EvalResult, Trace, error
```

Handlers fire in registration order; the first handler error stops `Run`. The handler gets its
own node's entry as `self` plus a read-only `Trace` `t` — the same value `Run` returns — with
exactly three methods: `t.All()` (every node's `TraceEntry`, registration order), `t.Get(name)`
(one node by short name), and `t.Ctx()` (this Run's context). `self` is the first argument,
handed in by the engine, so a handler never has to look up its own row by name (which was
fragile when an entry's name carried a dynamic suffix). Each `TraceEntry` exposes **Claim** (`Name`), **Ground** (`Ground` = the `ctx`
as-is), **Backing** (`Backing`), and **Verdict** — enough to audit, explain, or apply gradient
thresholds without any separate view. There is no direct attacker lookup; reason from
`t.All()[i].Verdict`. `ctx` is mutable (side effects propagate); the trace is the judgment
record. If you serialise the trace as JSON, keep `ctx` to serialisable values (`Ground = ctx`).

### Execution composition

`rule.Run(g)` declares that when a node is **Active**, its sub-graph `g` is Run with the same
ctx — a graph of graphs. Judgment composes *upward* through `Attacks` (verdict flows up);
execution composes *downward* through `Run` (the sub-graph's verdict stays isolated, only
errors propagate). Execution composition must be a DAG — cycles are rejected up front, depth
is capped at 64.

```go
order := g.Rule(orderPlaced)
order.RunOn(logOrder).Run(notifyGraph)   // Active order → Run the notify graph
```

The `RunOn` handler + `Run(g)` execution composition is available across the Go, TypeScript, Python, and C ports.

## Testing

`RunCases` runs table-driven policy tests with zero boilerplate:

```go
func TestAccessPolicy(t *testing.T) {
    g := buildAccessGraph()
    toulmin.RunCases(t, g, []toulmin.TestCase{
        {Name: "admin allowed",    Context: &Ctx{Role: "admin"},  Expect: toulmin.VerdictAbove(0)},
        {Name: "blocked IP",       Context: &Ctx{IP: "blocked"},  Expect: toulmin.VerdictAtMost(0)},
        {Name: "unauthenticated",  Context: &Ctx{User: nil},      Expect: toulmin.NoResult},
        {Name: "partial override", Context: &Ctx{Role: "editor"}, Expect: toulmin.VerdictBetween(0, 0.5)},
    })
}
```

| Expectation | Condition |
|---|---|
| `VerdictAbove(v)` | verdict > v |
| `VerdictAtMost(v)` | verdict <= v |
| `VerdictBetween(lo, hi)` | lo < verdict <= hi |
| `NoResult` | no active warrants |

## CLI

```bash
toulmin evaluate    # run example
```

## Framework Packages

Domain-specific frameworks built on the core. Pre-built rule functions and wrappers.

| Package | Domain | Key API |
|---|---|---|
| `pkg/toulmin` | Core engine | `Graph`, `EvalOption` |
| `tangostd/policy` | Access control (auth, IP, rate limit) | `Guard` (net/http middleware) |
| `tangostd/state` | State transitions (FSM) | `Machine.Can`, `Mermaid()` |
| `tangostd/approve` | Multi-step approval workflow | `Flow.Evaluate` |
| `tangostd/price` | Price judgment (coupons, membership) | `Pricer.Evaluate` |
| `tangostd/feature` | Feature flags (rollout, toggle) | `Flags.IsEnabled` |
| `tangostd/moderate` | Content moderation (hate speech, spam) | `Moderator.Review` |

The framework packages and the TANGO runtime packages (auth, cache, response, queue, …) live in their own repository, [github.com/toulminhq/tangostd](https://github.com/toulminhq/tangostd), imported as `github.com/toulminhq/tangostd/<package>`. This repository keeps only the core `pkg/toulmin`.

You can use the core without any framework. Writing your own rule functions — like the killer example in the [toulmin index](https://github.com/toulminhq/toulmin) — is the most flexible approach.

## TANGEUL

TANGEUL, the markdown policy language that compiles onto this engine (parser, validator, codegen, effect analysis, saga runtime and the `tango` CLI), lives in its own repository: [github.com/toulminhq/tango](https://github.com/toulminhq/tango).

## Name

This project implements the argumentation model of the philosopher Stephen Toulmin (1922–2009) and takes its name from that model. It is an independent project. It is not affiliated with, endorsed by, or sponsored by Stephen Toulmin, his estate, or any institution associated with him.

## License

MIT — see [`LICENSE`](LICENSE) and [`NOTICE`](NOTICE).
