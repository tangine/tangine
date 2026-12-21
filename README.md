# toulmin

<p align="center">
  <img src="images/toulmin.webp" alt="toulmin" width="100%">
</p>

[![version](https://img.shields.io/badge/version-1.0.0-blue)](https://github.com/toulminhq/toulmin/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow)](https://opensource.org/licenses/MIT)

**Stop nesting if-else. Declare rules, declare relationships.**

A rule engine for TypeScript, Python, Go, C, and Rust. Rules are functions. Exceptions are graph edges. No DSL. No sidecar. No new language.

This repository holds every toulmin port in one place, one folder per language (`go/`, `ts/`, `py/`, `c/`, `rust/`), together with the concepts they share and the papers. Each folder has its own README for installation, usage and API details.

## Ports

| Language | Folder | Package | Install |
|---|---|---|---|
| Go | [go/](https://github.com/toulminhq/toulmin/tree/main/go) | `github.com/toulminhq/toulmin/go/pkg/toulmin` | `go get github.com/toulminhq/toulmin/go/pkg/toulmin` |
| TypeScript | [ts/](https://github.com/toulminhq/toulmin/tree/main/ts) | npm `toulmin` | `npm install toulmin` |
| Python | [py/](https://github.com/toulminhq/toulmin/tree/main/py) | PyPI `toulmin` (planned) | `pip install toulmin` |
| C | [c/](https://github.com/toulminhq/toulmin/tree/main/c) | `toulmin` (C11 static library) | vendor the `c/` folder and `make build`, or `make install` (see its README) |
| Rust | [rust/](https://github.com/toulminhq/toulmin/tree/main/rust) | crate `toulmin` | `cargo add toulmin --git https://github.com/toulminhq/toulmin` |

The Go port is the reference implementation. Its manual for AI agents is [`go/MANUAL.md`](https://github.com/toulminhq/toulmin/blob/main/go/MANUAL.md).

## Example

### TypeScript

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

### Python

```python
g = Graph("api:access")
auth    = g.rule(is_authenticated)
blocked = g.counter(is_ip_blocked)
exempt  = g.except_(is_internal_ip)
blocked.attacks(auth)
exempt.attacks(blocked)

verdict, evidence = g.evaluate(MapContext())
```

### Go

```go
g := toulmin.NewGraph("api:access")
auth    := g.Rule(isAuthenticated)
blocked := g.Counter(isIPBlocked)
exempt  := g.Except(isInternalIP)
blocked.Attacks(auth)
exempt.Attacks(blocked)

verdict, evidence, err := g.Evaluate(ctx)
```

### C

```c
toulmin_graph *g = toulmin_graph_create("api:access");
toulmin_rule *auth    = toulmin_graph_rule(g, is_authenticated, NULL);
toulmin_rule *blocked = toulmin_graph_counter(g, is_ip_blocked, NULL);
toulmin_rule *exempt  = toulmin_graph_except(g, is_internal_ip, NULL);
toulmin_rule_attacks(blocked, auth);
toulmin_rule_attacks(exempt, blocked);

toulmin_eval_result *res = NULL;
if (toulmin_graph_evaluate(g, ctx, NULL, &res) == TOULMIN_OK) {
    bool allowed = res->verdict > 0;
    toulmin_eval_result_destroy(res);
}
```

Requirements evolve. Each day: 2 lines added, nothing else changes. Now the same evolution with if-else:

```go
// Monday
func isAuthenticated(ctx Context, backing Backing) (float64, any) {
    req, _ := ctx.Get("req")
    if req.(*Req).User != nil {
        return 1, nil
    }
    return -1, nil
}

// Thursday — 4 levels deep
if user != nil {
    if blockedIPs[ip] {
        if strings.HasPrefix(ip, "10.") { allow = true }
    } else if isRateLimited(ip) {
        if isPremium(user) {
            if !incidentMode { allow = true }  // losing track
        }
    } else { allow = true }
}
```

Each day: 2 lines added, nothing else changes. Now the same evolution with if-else:

```go
// Monday
if user != nil {
    if blockedIPs[ip] {
        if strings.HasPrefix(ip, "10.") {
            allow = true
        }
    } else {
        allow = true
    }
}

// Tuesday: "add rate limiting" — where does it go?
if user != nil {
    if blockedIPs[ip] {
        if strings.HasPrefix(ip, "10.") {
            allow = true
        }
    } else if isRateLimited(ip) {
        allow = false
    } else {
        allow = true
    }
}

// Wednesday: "premium users bypass rate limit"
if user != nil {
    if blockedIPs[ip] {
        if strings.HasPrefix(ip, "10.") {
            allow = true
        }
    } else if isRateLimited(ip) {
        if isPremium(user) {       // 3 levels deep
            allow = true
        }
    } else {
        allow = true
    }
}

// Thursday: "but not during incident response"
if user != nil {
    if blockedIPs[ip] {
        if strings.HasPrefix(ip, "10.") {
            allow = true
        }
    } else if isRateLimited(ip) {
        if isPremium(user) {
            if !incidentMode {     // 4 levels, losing track
                allow = true
            }
        }
    } else {
        allow = true
    }
}
```

toulmin: **2 lines per requirement, structure never changes.** if-else: **restructure everything, every time.**

## Core Concepts

The concepts below are shared by every port. Examples use Go names; see each folder's README for that language's API.

### Rules are functions

```typescript
// TypeScript — number v in [-1, +1], or boolean (true → +1, false → -1)
const fn: RuleFunc = (ctx, specs) => [number | boolean, unknown]

// Python — float v in [-1, +1], or bool (True → +1, False → -1)
def fn(ctx: Context, specs: list[Spec]) -> tuple[float | bool, Any]: ...

// Go
func fn(ctx Context, backing Backing) (float64, any) // v in [-1, +1]; the (bool, any) form is deprecated, removed in the next cleanup

// C
bool toulmin_rule_func(...);     /* register with toulmin_graph_rule / _counter / _except */
toulmin_verdict_func(... double *out_verdict); /* register with toulmin_graph_rule_verdict / _counter_verdict / _except_verdict */
```

- `ctx` = context with get/set for per-request facts (user, IP, context)
- `specs` = fixed criteria at graph declaration via `.with()` / `.with_spec()` / `.With()` (threshold, role name, config)
- Returns `(judgment, evidence)`. Evidence is any domain-specific type.

```typescript
const isInRole: RuleFunc = (ctx, specs) => {
    const user = ctx.get("user")
    if (!user) return [false, null]
    const role = (specs[0] as RoleSpec).role
    return [user.role === role, user.role]
}
```

### Defeats Graph

Three node types, two edge kinds:

| Node | Role |
|---|---|
| **Rule** | Claim — can be attacked |
| **Counter** | Counter-claim — attacks a rule (has own conclusion) |
| **Except** | Exception — attacks only (no own conclusion) |

```go
g := toulmin.NewGraph("voting")
auth     := g.Rule(isAdult)
criminal := g.Counter(hasCriminalRecord)
expunged := g.Except(isExpunged)
criminal.Attacks(auth)      // criminal record attacks adult
expunged.Attacks(criminal)  // expungement neutralizes criminal record
```

**Except is the differentiator.** "Exceptions to exceptions" cannot be structurally expressed with if-else. In a defeats graph, it's one edge.

**Supersedes is a crisp override.** `Attacks` weighs into the h-Categoriser; `winner.Supersedes(loser)` doesn't. While `winner`'s applicability `a_eff > 0`, `loser` is dropped from the tally outright — marked `Excluded` in the trace, never traversed — instead of merely having its verdict lowered. Use it when one rule must flatly take precedence over another rather than weigh against it.

`a_eff` is `winner`'s own `(v+1)/2` after its `Except` gates (see below); `Counter` rebuttals do not count, and a `Strict` winner keeps `(v+1)/2`. Any positive `a_eff`, even 0.3, excludes the whole loser. Example: a VIP discount supersedes the general discount. If a "suspended VIP" exception fully gates the VIP discount, the general discount is no longer excluded, so the customer still gets it; an exception with force 0.5 or a rebuttal against the VIP discount keeps the exclusion. An excluded rule keeps its own power to exclude (`X > Y > Z`: `Z` stays excluded even though `Y` is). Available in all four ports (`supersedes` in TS/Python, `toulmin_rule_supersedes` in C).

### Rebuttal cycles and normalization

The default mode rejects cycles. Select Recursive at evaluation time to allow self-attacks and mutual rebuttals. Each cyclic strongly connected component updates synchronously from the preceding round. In all five languages, every node must reach the unique claim outside all cycles. A terminal cycle fails validation before rule execution.

Both modes accept Alpha and N. Each defaults to 1 when omitted or zero. Negative and nonfinite values are invalid. The rebuttal sum uses the attacker's strength after its own attackers have been accounted for.

```
h_j = (verdict_j + 1) / 2
S   = (Σ F_ji · h_j^N) / Alpha
```

Increasing Alpha reduces sensitivity to rebuttals. Increasing N attenuates partial rebuttals. Neither affects exception gates. Internal attack strengths start at zero. The maximum absolute verdict change must reach 1e-12 or less within 4,096 rounds or evaluation fails. Exception cycles, supersede cycles and execution cycles remain invalid.

In the shared test, rules A and B return 1 and 0.4. A attacks B with force 0.7 and B attacks A with force 0.3. Exception E returns 0 and attacks A with force 0.25. With Alpha 1.5 and N 2, applicability is 0.875 for A and 0.7 for B. A attacks a separate terminal claim. The internal verdicts of A and B are 0.65684948704 and 0.06039114986.

### Verdict

h-Categoriser computes a continuous value `[-1, +1]`:

```
raw(a) = w(a) / (1 + Σ raw(attackers))
verdict = 2 × raw - 1
```

| Verdict | Meaning |
|---|---|
| +1.0 | Confirmed |
| 0.0 | Undecided |
| -1.0 | Fully rebutted |

Not binary. **The framework interprets**:

- Security: `verdict ≤ 0` → deny
- Moderation: `verdict ≤ 0` → block, `0 < v ≤ 0.3` → flag, `> 0.3` → allow
- Feature flags: `verdict > 0` → enabled

### Graded rules, exceptions, and attack force

A rule function may return how much it applies instead of a plain yes/no. All four ports share the semantics below; the Go names are used in the examples.

| | Go | TypeScript | Python | C |
|---|---|---|---|---|
| graded rule | `(float64, any)` | `[number, unknown]` | `(float, Any)` | `toulmin_verdict_func` + `toulmin_graph_*_verdict` |
| attack force | `Attacks(t, f)` | `attacks(t, f)` | `attacks(t, force=f)` | `toulmin_rule_attacks_with_force(r, t, f)` |
| applicability | `EvalResult.Applicability` | `applicability` | `applicability` | `toulmin_eval_result.applicability` |
| rule's own v | `TraceEntry.RuleVerdict` | `ruleVerdict` | `rule_verdict` | `toulmin_trace_entry.rule_verdict` |
| invalid force / qualifier | panic | throws | `ValueError` | `TOULMIN_ERR_INVALID_ARG` |
| invalid rule verdict | `Evaluate` error | error | `RuntimeError` | `TOULMIN_ERR_RULE` |

In TypeScript and Python a return value that is neither a number nor a boolean (`undefined`, `None`) is an error, not "false".

```go
func fn(ctx Context, backing Backing) (float64, any) // v in [-1, +1]
```

| `v` | Meaning |
|---|---|
| `+1` | fully applies (the old `true`) |
| `0` | **half applies** |
| `-1` | does not apply (the old `false`) |

**"Does not apply" is −1, not 0. Zero means "half applies".** A rule written with bool habits that returns `0, nil` for "no" does not switch off: it stays Active with applicability 0.5, its attackers are evaluated, and it still weighs into the graph. The verdict silently comes out wrong, and **the engine cannot detect this — 0 is a legal value, so you must watch for it yourself.** Return `-1` when the rule does not apply.

- `v` must be in `[-1, +1]`. NaN or anything outside the range is an error: `Evaluate`/`Run` stop and return `rule "<id>": rule verdict <v> out of range [-1, 1]`, the same path as a panicking rule.
- The old Go `(bool, any)` rule signature is deprecated and removed in the next cleanup; write `(float64, any)` and return `1` / `-1`.
- A node is Active when `v > -1`. Only `v == -1` skips evaluating its attackers (lazy evaluation).
- `TraceEntry.RuleVerdict` records the rule's own `v`; `TraceEntry.Activated` is kept as `v > -1`.

Counter and Except are now computed differently:

```
a      = (v + 1) / 2                               own applicability
S      = Σ_counter  F · (v_j + 1) / 2              rebuttals: denominator
a_eff  = a · Π_except (1 − F · (v_j + 1) / 2)      exceptions: multiplicative gate
raw    = q · a_eff / (1 + S)
verdict = 2 · raw − 1
```

- A **Counter** (rebuttal) argues against the conclusion and stays in the denominator, as before.
- An **Except** (exception) says the rule does not apply here: it scales down the target's applicability instead of adding to the denominator. One fully applying exception gates its target to `-1`; three exceptions with `v = 0.5` each leave `(1 − 0.75)³ ≈ 0.016` of the applicability. (Before, three exceptions only pulled a target down to `-0.5`.)
- `Strict` rules ignore both. `Supersedes` excludes only while the superseder's `a_eff > 0`, so an exception that fully gates the superseder lifts its exclusion.
- `EvalResult.Applicability` reports `a_eff` for each warrant.

`Attacks` takes an optional force `F` in `[0, 1]`, default `1`:

```go
blocked.Attacks(auth)       // F = 1 (unchanged behaviour)
hint.Attacks(auth, 0.3)     // a weak rebuttal
partial.Attacks(rule, 0.5)  // an exception that removes at most half of the applicability
```

`F` scales both the rebuttal term and the exception gate. More than one force value, NaN, or a value outside `[0, 1]` panics at declaration, like `Qualifier`.

### Level

Orthogonal to the continuous verdict, each rule carries a crisp reporting `Level` — `Unset` / `Fail` / `Review` — for downstream aggregation (e.g. any `Fail` → FAIL, else any `Review` → REVIEW, else PASS). By default a `Counter` reports `Fail` and an `Except` reports `Review`; `rule.Level(l)` overrides that (even back to `Unset`). It surfaces as `TraceEntry.Level`.

```go
overdrawn := g.Counter(isOverdrawn).Level(toulmin.Fail)
```

## Run

`Evaluate` returns one verdict and its evidence and records the successful judgment in the context. `Run` judges first, **then acts**: it
does a full pass, then fires one handler per **Active** node. A node is Active when its rule
applied **and** prevailed (`activated && verdict > 0`) — that is the only event. To inspect
any other node's outcome, read the returned trace: `verdict > 0` prevailed, `verdict <= 0`
defeated, `activated == false` did not apply.

**Execution composition.** A rule can declare that when its node is **Active**, a sub-graph is
Run with the same ctx — a graph of graphs. Judgment composes *upward* through `Attacks` (verdict
flows up); execution composes *downward* through `Run` (the sub-graph's verdict stays isolated,
only errors propagate). Execution composition must be a DAG — cycles are rejected up front, depth
is capped at 64.

The `RunOn` handler + `Run(g)` execution composition is available across the Go, TypeScript, Python, and C ports. Handler signatures, the trace API, evaluation options, specs, test helpers and framework packages are documented in each language folder (see [Ports](#ports)).

## TANGEUL

TANGEUL, the markdown policy language that compiles onto this engine (parser, validator, codegen, effect analysis, saga runtime and the `tango` CLI), lives in its own repository: [github.com/toulminhq/tango](https://github.com/toulminhq/tango).

## Why toulmin

### vs if-else

- Adding a rule: `new.Attacks(existing)` one line vs refactoring entire nesting
- Exception handling: edge declaration vs conditions inside conditions
- Audit trail: `Evaluate(EvalOption{Trace: true})` built-in vs separate logging
- Testing: unit test each rule function vs combinatorial explosion

### vs OPA/Casbin/Cedar

| | toulmin | OPA | Casbin | Cedar |
|---|---|---|---|---|
| Rule language | **TS/Python/Go/C functions** | Rego (DSL) | PERM model (config) | Cedar (DSL) |
| Exception handling | **defeats graph** | rule priority | policy priority | forbid/permit |
| Exception of exception | **Except** | none | none | none |
| Judgment | **continuous [-1,1]** | allow/deny | allow/deny | allow/deny |
| Audit trail | **Trace built-in** | Decision log | none | none |
| Dependencies | **Zero** | Go + Rego runtime | Go | Rust + FFI |
| Learning curve | Know your language | Learn Rego | Learn PERM model | Learn Cedar syntax |

### Academic Foundation

| Component | Source |
|---|---|
| 6-element argumentation | Toulmin (1958) |
| strict/defeasible/defeater | Nute (1994) |
| h-Categoriser | Amgoud & Ben-Naim (2013, 2017) |

## Papers

- [Claim, Not Fact: Applying Toulmin's Argumentation Model to Software Rule Engines](paper-toulmin-applying.md) ([한국어](paper-toulmin-applying.ko.md)) — CC BY 4.0 (see `NOTICE`)

## Used By

- **[filefunc](https://github.com/park-jun-woo/filefunc)** — LLM-native Go code structure tool. The `validate` command uses toulmin defeats graph to handle rule exceptions (F5, F6, etc.).

## Name

This project implements the argumentation model of the philosopher Stephen Toulmin (1922–2009) and takes its name from that model. It is an independent project. It is not affiliated with, endorsed by, or sponsored by Stephen Toulmin, his estate, or any institution associated with him.

## Contributors

[Park Jun Woo](https://github.com/park-jun-woo) leads design and development. [OpenAI Codex](https://github.com/codex) and Claude contributed to the implementation and documentation.

## License

MIT. The papers are CC BY 4.0 — see `NOTICE`.
