//ff:func feature=engine type=engine control=sequence
//ff:what recordTrace — executes rule function and appends trace entry on first visit
package toulmin

import "fmt"

// recordTrace runs the rule function for id and records a TraceEntry.
// Called once per node when calcTrace visits it for the first time.
// When duration is true, records the rule function's measured execution time
// (on a memo hit, the time measured when it ran).
// Sets ec.err if the rule function panics or returns an out-of-range verdict.
func (ec *evalContext) recordTrace(id string, ctx Context, duration bool) {
	ec.ran[id] = true
	v, evidence, dur, err := ec.callRule(id, ctx)
	if !duration {
		dur = 0
	}
	if err != nil {
		ec.err = fmt.Errorf("rule %q: %w", id, err)
		return
	}
	ec.setOutcome(id, v, evidence)
	role := ec.roleMap[id]
	if role == "" {
		role = inferRole(ec.strMap, ec.attackerSet, id)
	}
	ec.trace = append(ec.trace, TraceEntry{
		Name:        id,
		Role:        role,
		Activated:   ec.active[id],
		RuleVerdict: v,
		Verdict:     v,
		Qualifier:   ec.qualMap[id],
		Evidence:    ec.evidence[id],
		Backing:     ec.backingMap[id],
		Duration:    dur,
		Level:       ec.effectiveLevel(id, role),
	})
}
