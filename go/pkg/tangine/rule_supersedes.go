//ff:func feature=engine type=engine control=sequence
//ff:what Supersedes — declares that this rule supersedes (crisply excludes) the target rule
package tangine

import "fmt"

// Supersedes declares a supersede edge: when this rule's effective applicability
// a_eff > 0 (supported applicability after Except gates; Counter rebuttals do not count),
// target is crisply excluded from the tally. An exception that fully gates this rule
// therefore lifts the exclusion. Unlike Attacks, this edge never enters the
// shunting traversal — it only sets target's TraceEntry.Excluded.
func (r *Rule) Supersedes(target *Rule) {
	if r == nil || r.graph == nil {
		if target != nil && target.graph != nil {
			target.graph.wiringErr = fmt.Errorf("tangine: invalid edge source")
			target.graph.touch()
		}
		return
	}
	if target == nil || target.graph != r.graph {
		r.graph.wiringErr = fmt.Errorf("tangine: supersede target must belong to graph %q", r.graph.name)
		r.graph.touch()
		return
	}
	r.graph.supersedes = append(r.graph.supersedes, defeatEdge{
		fromIndex: r.idx, toIndex: target.idx, from: r.graph.rules[r.idx].Name,
		to: r.graph.rules[target.idx].Name,
	})
	r.graph.touch()
}
