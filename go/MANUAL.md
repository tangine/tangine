# tangine — Manual for AI Agents

Toulmin argumentation-based rule engine for Go. Rules are Go functions. Engine builds defeats graph and computes the verdict with signed divisive normalization (called *shunting* in the code comments).

## Framework Packages

| Package | Description | README |
|---|---|---|
| `pkg/tangine` | Core engine (Graph, Rule, Evaluate, Run, Tick) | `pkg/tangine/README.md` |
| `tangstd/policy` | Policy judgment (auth, IP, rate limit, net/http Guard) | tangbiz `go/pkg/policy/README.md` |
| `tangstd/state` | State transition (Machine, Mermaid diagram) | tangbiz `go/pkg/state/README.md` |
| `tangstd/approve` | Approval workflow (multi-step Flow) | tangbiz `go/pkg/approve/README.md` |
| `tangstd/price` | Price judgment (DiscountSpec, Pricer) | tangbiz `go/pkg/price/README.md` |
| `tangstd/feature` | Feature flags (Flags, rollout, net/http Require/Inject) | tangbiz `go/pkg/feature/README.md` |
| `tangstd/moderate` | Content moderation (Classifier, 3-level action) | tangbiz `go/pkg/moderate/README.md` |

Framework packages and TANGDOWN runtime packages (rule/do function contract, `Funcs` registries) live in separate repositories. `tangstd/<package>` is the logical path used in TANGDOWN documents; the Go import path is `github.com/tangine/<module>/go/pkg/<package>`, e.g. `tangstd/policy` is `github.com/tangine/tangbiz/go/pkg/policy`. The table in the [tangstd README](https://github.com/tangine/tangstd) lists the module of each package. Only the core `pkg/tangine` stays here.

TANGEUL (markdown policy language, `tangdown` CLI) lives in its own repository: https://github.com/tangine/tangdown.

## How to Navigate

1. Read `codebook.yaml` — project vocabulary
2. Full read only the files you need, then work

---

## Core Concepts

### Rule

```go
func(ctx Context, backing Backing) (float64, any)
```

Returns `(verdict, evidence)`: the verdict is in [-1, 1], `+1` fully applies and `-1` does not apply (not `0`, which means "half applies"). The old `(bool, any)` form is deprecated and removed in the next cleanup. `ctx` is a Context interface with `Get(key string) (any, bool)` and `Set(key string, value any)`. `backing` receives judgment criteria from graph declaration via `.With()`.

### Spec Interface

```go
type Spec interface {
    SpecName() string
    Validate() error
}
```

Spec structs must implement `SpecName()` (returns identifier for ruleID) and `Validate()` (validates fields at registration time). Rules that don't need criteria omit `.With()` and receive an empty `backing`. Func fields in Spec structs are forbidden — `With()` rejects them via internal validation.

Structured string-list criteria additionally implement `StringLister`:

```go
type StringLister interface { StringList() []string }
```

`tangine.NewStringListSpec(name, items)` copies its input and returns a Spec whose `SpecName()` is the Definition name. TANGEUL `is in` uses exact, case- and whitespace-sensitive membership for this structured value; commas inside an item remain data. The legacy comma-separated literal right side remains supported.

### Ground vs Spec

| | Ground | Spec |
|---|---|---|
| What | Facts about judgment target | Judgment criteria |
| When | Per request (runtime) | Fixed at declaration |
| Passed by | `ctx.Set(key, value)` before `Evaluate(ctx)` | `g.Rule(fn).With(spec)` |
| Example | User, IP, request context | Threshold, role name, config |

### Strength

| Strength | Effect |
|---|---|
| Strict | Ignores every incoming edge (support, rebuttal, exception); only the qualifier applies |
| Defeasible | Accepts incoming edges |
| Defeater | Outgoing attack edges only, no own verdict |

### Defeats Graph

- **Rule**: node that can be attacked
- **Counter**: node that attacks a rule (has own conclusion); enters the target's rebuttal sum `A`
- **Except**: node that attacks without own conclusion; multiplies the target's gate `G`
- **Support**: `source.Supports(target, force)` adds to the target's support sum `S`

Distinction is in **graph position** (defeat edges), not function signature.

### Verdict

```
z(j) = max(0, v(j))                        signal of source j
S    = Σ Supports  F · z(j)^N
A    = Σ Attacks   F · z(j)^N              (Except edges excluded)
G    = Π Except    (1 − F · z(j))          (no exponent)
D    = Alpha + S + A
u    = (Alpha · v0 + S − A) / D
v    = q · G · (1 + u) − 1                 clamped to [-1, 1]
a_eff = G · (Alpha · (1 + v0)/2 + S) / (Alpha + S)
```

`v0` is the rule function's own verdict, `F` the edge force in `[0, 1]` (default 1), `q` the qualifier. `Alpha` and `N` come from `EvalOption` and default to 1. A source with a verdict of 0 or below sends no signal. `a_eff` is the effective applicability: Counter rebuttals do not enter it.

Example with defaults: a `+1` rule attacked by one `+1` Counter has `S = 0`, `A = 1`, `D = 2`, `u = 0`, so `v = 0`. With three such Counters, `D = 4`, `u = -0.5`, `v = -0.5`.

The equation has the same form as divisive normalization. It does not claim to reproduce a biological implementation or time course.

`+1.0` confirmed, `0.0` undecided, `-1.0` fully rebutted. `> 0` warrant prevails, `< 0` rebuttal prevails.

### Qualifier

`0.0–1.0` float. Default `1.0`. Scales the node's result after the exception gate: `v = q · G · (1 + u) − 1`.

### Rule Identity

`ruleID = funcID + "#" + specs` when specs are attached, where each spec contributes `SpecName()` followed by its JSON value (sorted, joined with `+`). `ruleID = funcID` without specs. Same function + different spec = different rule.

---

## Writing Rules

```go
func CheckOneFileOneFunc(ctx tangine.Context, backing tangine.Backing) (float64, any) {
    gf, _ := ctx.Get("file")
    f := gf.(*FileGround)
    if len(f.Funcs) > 1 {
        return 1, &Evidence{Got: len(f.Funcs), Expected: 1}
    }
    return -1, nil
}
```

---

## Graph API

Rule/Counter/Except return `*Rule` reference with builder pattern. Attacks is a method on `*Rule`.

```go
g := tangine.NewGraph("voting")
w := g.Rule(IsAdult)                           // spec/qualifier optional via builder
r := g.Counter(HasCriminalRecord)
r.Attacks(w)

ctx := tangine.NewContext()
verdict, evidence, err := g.Evaluate(ctx)                                                          // default (matrix)
verdict, evidence, err = g.Evaluate(ctx, tangine.EvalOption{Method: tangine.Recursive})             // allows cycles
verdict, evidence, err = g.Evaluate(ctx, tangine.EvalOption{Trace: true})                           // with trace
verdict, evidence, err = g.Evaluate(ctx, tangine.EvalOption{Duration: true})                        // with duration (trace auto-enabled)
```

Each graph evaluates one claim. All `Attacks` and `Supports` paths must end at the same general rule, which must lie outside any cycle. Empty graphs and multiple sinks fail before any rule executes. Supersedes is a reporting relation and does not connect separate claims.

`Evaluate` returns the continuous claim verdict (`float64`), the claim rule's own evidence (`any`), and an `error`. `EvaluateTrace` also returns the current call's `[]TraceEntry` before the error. Evaluate independent claims in separate graphs. A subsequent graph can use `ctx["judgments"][name]["verdict"]` as ground for a new claim.

### Crisp Edges — Supersedes & Level

Two crisp (non-gradual) methods on `*Rule` sit alongside `Attacks`, feeding downstream
reins-style aggregation orthogonal to the `[-1, 1]` verdict.

| Method | File | Effect |
|---|---|---|
| `rule.Supersedes(target)` | rule_supersedes.go | When this rule's applicability **`a_eff > 0`** (own verdict and support after Except gates, see [Verdict](#verdict); Counter rebuttals do not count; Strict keeps `(v0+1)/2`), `target` is crisply **excluded** from the tally: `target`'s `TraceEntry.Excluded` is set. The supersede edge never enters the verdict computation: `target`'s verdict and its own `Attacks`/`Supports` stay in effect (distinct from `Attacks`, which contributes a gradual rebuttal). |
| `rule.Level(l)` | rule_level.go | Set the crisp reporting `Level` (`Unset`/`Fail`/`Review`). The explicit value — including `Level(Unset)` — overrides the role-based default. Chains. |

```go
r := g.Counter(IsOverdrawn)
r.Level(tangine.Fail)               // report Fail (already the counter default; explicit here)
r.Supersedes(pending)               // while IsOverdrawn has a_eff > 0, pending is excluded, not merely attacked
g.Except(IsPending).Level(tangine.Review)
```

**Effective Level** — the value written to `TraceEntry.Level` on both the `Run` and
`Evaluate`-with-`Trace` paths — resolves as: an explicit `rule.Level(l)` wins (even
`Level(Unset)`, which opts out of the default); otherwise the role-based default applies —
`counter` → `Fail`, `except` → `Review`, everything else (incl. `rule`) → `Unset`.

### EvalOption

```go
type EvalOption struct {
    Method   EvalMethod // Matrix (default) | Recursive
    Alpha    float64    // weight of the rule's own verdict; 0 selects 1
    N        float64    // exponent on support and rebuttal signals; 0 selects 1
    Trace    bool       // collect TraceEntry per warrant
    Duration bool       // measure per-rule execution time (auto-enables Trace)
}
```

| Method | Description |
|---|---|
| `Matrix` (default) | Lazy evaluation of an acyclic graph; a cycle is an error |
| `Recursive` | Same computation, and cyclic components are solved by synchronous fixed-point iteration (see [Cycles](#cycles)) |

Negative or non-finite `Alpha`/`N` and unknown methods return an error.

### EvalResult / TraceEntry

```go
type EvalResult struct {
    Name     string       `json:"name"`
    Verdict  float64      `json:"verdict"`
    Evidence any          `json:"evidence,omitempty"`
    Applicability float64 `json:"applicability"` // a_eff in [0, 1]
    Trace    []TraceEntry `json:"trace"`
}

type TraceEntry struct {
    Name      string        `json:"name"`             // = Claim
    Role      string        `json:"role"`
    Activated bool          `json:"activated"`
    RuleVerdict float64     `json:"rule_verdict"`     // the rule function's own v0, before incoming edges
    Qualifier float64       `json:"qualifier"`
    Verdict   float64       `json:"verdict"`
    Evidence  any           `json:"evidence,omitempty"`
    Ground    any           `json:"ground,omitempty"` // = ctx as-is
    Backing       Backing         `json:"backing,omitempty"`  // = Backing
    Duration  time.Duration `json:"duration,omitempty"`
    Excluded  bool          `json:"excluded,omitempty"` // crisply superseded out of the tally
    Level     Level         `json:"level"`              // crisp reporting level (no omitempty: Unset is meaningful)
}
```

A `TraceEntry` records, per node, *what* was judged and *on what basis*:

| Field | Toulmin element | Meaning |
|---|---|---|
| `Name` | **Claim** | node short name (the claim being judged) |
| `Ground` | **Ground** | the `ctx` the rule saw (facts), stored as-is |
| `Backing` | **Backing** | the fixed Backing attached at declaration |
| `Verdict` | — | node verdict `[-1, 1]` (`> 0` prevailed, `<= 0` defeated) |
| `RuleVerdict` | — | the rule function's own verdict `v0`, before incoming edges |
| `Activated` | — | `RuleVerdict > -1`; a non-Strict node at `-1` also becomes active when it receives support (`S > 0`) |
| `Excluded` | — | crisply superseded out of the tally by a `Supersedes(this)` rule with `a_eff > 0` (reporting only; the verdict is unaffected) |
| `Level` | — | crisp reporting level (`Unset`/`Fail`/`Review`); serialised without `omitempty` since `Unset` (0) means "no level to report", not absent |

> ⚠️ `Ground = ctx` is stored verbatim. If you `json.Marshal` a trace, make sure `ctx`
> holds only serialisable values, or marshalling will fail.

### Fact — Structured Evidence

`Fact{Where, Expected, Actual any}` (`fact.go`) is an optional convention for the `any`
evidence a rule function returns as its second value:

```go
func CheckBalance(ctx tangine.Context, backing tangine.Backing) (float64, any) {
    bal, _ := ctx.Get("balance")
    if bal.(int) < 0 {
        return 1, tangine.Fact{Where: "account.balance", Expected: ">= 0", Actual: bal}
    }
    return -1, nil
}
```

The engine never requires or interprets `Fact` — it flows through unchanged into
`TraceEntry.Evidence` / `EvalResult.Evidence`, and consumers type-assert `evidence.(Fact)`
to recover a located, quantified violation. Recovery **per rule ID** needs no new API:
`Trace.All()` / `Trace.Get(name)` (whole graph) and `EvalResult.Name` + `.Evidence`
(per warrant) already provide it. Determinism of `(verdict, root-cause rule ID, Fact)`
holds as long as each rule function is itself pure/deterministic.

TANGEUL judgment expressions (`tangdown:Rules`) **auto-generate** these witness Facts rather
than have the author hand-build them: the rule compiles to a `(float64, any)` function (±1) whose
evidence is the located/quantified Fact of the leaf where short-circuit evaluation stopped
(the witness), flowing through the same `TraceEntry.Evidence` channel as a hand-written
Fact. The reference evaluator and the code generator (both in the tangdown repository,
https://github.com/tangine/tangdown) produce it identically, so the engine sees no difference between an authored and an
auto-generated Fact.

### Node Handler (Run)

`Run` is a pre-judge → post-act variant of `Evaluate`. It evaluates the whole graph
(full pass, Trace/Duration forced off), fires each Active node's run handler, and Runs any
sub-graph declared on an Active node (execution composition, below).

There is a single node event: **Active**. A node is Active when its rule applied **and**
prevailed (`Activated && Verdict > 0`); only then does its `RunOn` handler fire. There are
no Defeated/Inactive events — to inspect any other node's outcome, filter the `Trace`:
`Verdict > 0` prevailed, `Verdict <= 0` defeated (incl. `0`), `Activated == false` did not apply.

```go
g.Rule(Authenticate).
    RunOn(func(self tangine.TraceEntry, t tangine.Trace) error {
        return audit(self)               // self = this handler's own node, handed in directly
    })

results, trace, err := g.Run(ctx) // []EvalResult, Trace, error

type NodeHandler func(self TraceEntry, t Trace) error
```

The handler receives its own node's entry as **`self`** plus a read-only **`Trace`** `t` — the
same value `Run` returns, so the handler's view and the caller's view are symmetric. `Trace`
has exactly three methods:

| Method | Returns | Meaning |
|---|---|---|
| `t.All()` | `[]TraceEntry` | every node's entry in registration order |
| `t.Get(name)` | `(TraceEntry, bool)` | one node's entry by short name |
| `t.Ctx()` | `Context` | this Run's context |

- **`self` is the first argument**, handed in by the engine — no name lookup needed. (A node's
  trace-entry name can carry a dynamic suffix, so `t.Get("X")` for one's own row was fragile;
  `self` removes that.) Think class ranking: `t.All()` is the whole class's report card, `self`
  is the one row that is you; `t.Get(other)` reads a classmate's row.
- `t.Ctx()` exposes this Run's `Context` for side effects or reading sub-graph state. Each
  `TraceEntry.Ground` also carries the ctx, but as `any`; `t.Ctx()` exposes it typed.

Handlers fire in rule registration order (deterministic). Before any handler fires, `Run`
assembles one `Trace` of every node and shares it with all handlers, so a handler can read the
whole graph's final state (audit, explanation, gradient thresholds via `t.All()[i].Verdict`) —
mutating `ctx` never changes verdicts already recorded. A handler error or panic stops `Run`
immediately and is returned together with the trace built before dispatch. Nodes without a
handler pass through silently. `Evaluate` is unchanged and fires no handlers (stays idempotent).

> There is no direct **Attackers** lookup. `TraceEntry` carries no defeat-edge info, so the
> previous `RunView.Attackers(name)` is gone; reason about outcomes from `t.All()[i].Verdict`.

### Execution Composition (graph-of-graphs)

`(r *Rule) Run(g *Graph) *Rule` declares an **execution edge**: when this node is `Active`,
the sub-graph `g` is Run with the *same* `ctx`. It is the execution counterpart of `Attacks`
(a defeat edge). `Attacks` composes **judgment** — an attacker's verdict flows *up* into its
target; `Run` composes **execution** — an Active node drives a child graph *down*, with its
verdict isolated.

```go
notify := buildNotifyGraph()
g.Rule(OrderPlaced).
    RunOn(func(self tangine.TraceEntry, t tangine.Trace) error { return log(self) }).
    Run(notify)   // when OrderPlaced is Active, Run notify
```

- **Active-only.** A sub-graph Runs only for `Active` nodes; non-Active nodes never trigger one.
- **Handler first, then sub-graph.** For an Active node, its `RunOn` handler fires before its sub-graph is Run. `RunOn` and `Run(g)` coexist.
- **ctx flows down, verdict isolated.** The same mutable `ctx` is shared with the sub-graph (side effects propagate); the sub-graph's verdicts are *not* merged into the parent — only errors propagate, wrapped as `run "node" → "subgraph": ...`.
- **Each level gets its own trace.** The `Trace` passed to a sub-graph's handlers covers that sub-graph, not the parent.
- **DAG, enforced.** Execution composition must be acyclic. `Run` rejects a static cycle once at the top-level entry via `detectRunCycle` — a 3-color DFS over `RunGraph` edges keyed by `*Graph` identity; a shared sub-graph reached by two paths (diamond) is legal. A runtime depth guard (`runMaxDepth = 64`) backstops runaway composition (`run depth exceeded 64`).
- `Run(nil)` causes evaluation to fail.

The `RunOn` handler + `Run(g)` execution composition above is available in the Go, TypeScript, and Python ports.

### Same Function, Different Spec

```go
g1 := tangine.NewGraph("limit-100")
w1 := g1.Rule(CheckThreshold).With(&ThresholdSpec{Max: 100})
r := g1.Counter(HasExemption).With(&ExemptionSpec{Type: "vip"})
r.Attacks(w1)

g2 := tangine.NewGraph("limit-200")
g2.Rule(CheckThreshold).With(&ThresholdSpec{Max: 200}).Qualifier(0.8)
```

The two limits are separate claims, so each has its own graph.

---

## Testing Helper

`RunCases` eliminates boilerplate for table-driven policy tests.

```go
func TestAccessPolicy(t *testing.T) {
    g := buildAccessGraph()
    tangine.RunCases(t, g, []tangine.TestCase{
        {Name: "admin allowed",  Context: adminCtx,  Expect: tangine.VerdictAbove(0)},
        {Name: "blocked IP",     Context: blockedCtx,  Expect: tangine.VerdictAtMost(0)},
        {Name: "unauthenticated", Context: unauthCtx,     Expect: tangine.NoResult},
    })
}
```

### TestCase

```go
type TestCase struct {
    Name    string      // sub-test name
    Context Context     // passed to Evaluate (use NewContext())
    Option  EvalOption  // zero value for defaults
    Expect  Expectation // verdict assertion
}
```

### Expectation

| Function | Condition |
|---|---|
| `VerdictAbove(v)` | verdict > v |
| `VerdictAtMost(v)` | verdict <= v |
| `VerdictBetween(lo, hi)` | lo < verdict <= hi |
| `NoResult` | no active warrants (empty results) |

---

## Cycles

Cycles are checked at evaluation time, before any rule executes.

- `Matrix` (default): any cycle of `Attacks`/`Supports` edges is an error (DFS).
- `Recursive`: such cycles are allowed, including self-attack. Each cyclic component starts from the rules' own verdicts and updates all its nodes at once from the previous round: `v_next = v_prev + (1 − exp(−D)) · (v − v_prev)`, where `v` and `D` are the [Verdict](#verdict) values computed from the previous round. It stops when the largest `|v − v_prev|` is at most `1e-12`. If that does not happen within 4,096 rounds, evaluation returns an error and the previous judgment record is kept. Convergence is not guaranteed; a large `N` can prevent it.
- Each rule function in a cycle still runs once; only the numbers iterate.

Always rejected, also with `Recursive`: an Except inside a cycle, a cycle that is itself the terminal component (the claim must be outside), a cycle of `Supersedes` edges, and an execution cycle of `Run(g)` sub-graphs.

---

## Tick — Rounds Across Graphs

```go
func Tick(ctx Context, graphs, stops []*Graph, options map[string]EvalOption) (map[string]EvalResult, error)
func TickWithAction(ctx Context, graphs, stops []*Graph, options map[string]EvalOption, action func(Context) error) (map[string]EvalResult, error)
```

`Tick` advances one round over independent claims that read each other through `ctx["judgments"]`.

1. Every graph in `graphs` reads the same snapshot of the previous tick, so their order does not matter. A participant without a record starts at verdict `0` with no evidence.
2. `TickWithAction` then calls `action` once. Its context exposes this tick's `graphs` judgments and forwards ordinary writes to `ctx`.
3. Every graph in `stops` reads all of this tick's `graphs` judgments and the previous tick's `stops` judgments.
4. Judgments are published to `ctx` only after both phases succeed. On an error nothing is published, but external effects and context writes made by `action` are not rolled back.

The result maps each stop graph's name to its `EvalResult`; the caller decides how to combine them. Both lists must be non-empty and all graph names distinct and non-empty. `options` is keyed by graph name; an unknown name is an error.

---

## TANGEUL — Markdown Policy Language

TANGEUL (document shape, Evaluate/Run duality, effect summary, `.geul` stream, `tangdown` CLI) is maintained in its own repository: https://github.com/tangine/tangdown.

---

## Commands

```bash
tangine evaluate                              # run example
```

---

## Evaluation Flow

```
0. Validate edges, cycles and the single claim → error before any rule runs
   (Matrix rejects every cycle; Recursive accepts cycles outside the claim)
1. Start at the claim → run func(ctx, backing) → v0
2. v0 = -1 and no support edge (or Strict) → verdict -1, incoming edges skipped
3. Otherwise evaluate the sources recursively; each sends max(0, v)
4. Combine: u = (Alpha·v0 + S − A) / (Alpha + S + A), v = q·G·(1 + u) − 1
   (Strict: v = q·(1 + v0) − 1; its sources are not evaluated)
5. Cyclic component (Recursive) → iterate step 4 to a fixed point
6. Cache per ruleID — each rule runs at most once per evaluation
7. Evaluate runs only the rules it reaches (with Trace, also superseding rules); Run evaluates every node
```

---

## Common Mistakes

| Mistake | Fix |
|---|---|
| Rule func wrong signature | `func(ctx Context, backing Backing) (float64, any)` |
| Chaining calls | Rule/Counter/Except return `*Rule` with builder pattern — spec/qualifier are optional |
| Attacks without registration | Must Rule/Counter/Except first to get `*Rule` |
| Verdict 0.0 as allow/deny | 0.0 = undecided — threshold is framework's decision |
| Confusing context and spec | ctx = per-request facts via Get/Set, spec = fixed criteria at declaration |
| Passing `nil` as a spec | Omit `.With()` when no spec is needed |
| Func field in Spec struct | `With()` rejects func fields via internal validation — use plain data fields only |

### Spec Replaces Closures

Same function + different spec values — no closure factories needed. `ruleID` distinguishes them.

```go
g := tangine.NewGraph("example")
r1 := g.Counter(HasRole).With(&RoleSpec{Role: "admin"})   // distinct ruleID: Role "admin"
r2 := g.Counter(HasRole).With(&RoleSpec{Role: "editor"})  // distinct ruleID: Role "editor"
r1.Attacks(someRule)
r2.Attacks(someRule)
```

### Verdict 0.0 Threshold

- **Security**: `verdict <= 0` → deny
- **Moderation**: `verdict < 0.3` → flag
- **Feature flags**: `verdict > 0` → enabled

Engine computes verdict. Framework interprets it.
