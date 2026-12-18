//ff:func feature=engine type=engine control=sequence
//ff:what connect — share validation and plan invalidation for signed edges
package toulmin

import "fmt"

func (r *Rule) connect(target *Rule, support bool, force ...float64) {
	if r == nil || r.graph == nil {
		if target != nil && target.graph != nil {
			target.graph.wiringErr = fmt.Errorf("toulmin: invalid edge source")
			target.graph.touch()
		}
		return
	}
	if target == nil || target.graph != r.graph {
		r.graph.wiringErr = fmt.Errorf("toulmin: edge target must belong to graph %q", r.graph.name)
		r.graph.touch()
		return
	}
	f, err := attackForce(force)
	if err != nil {
		r.graph.wiringErr = err
		r.graph.touch()
		return
	}
	r.graph.defeats = append(r.graph.defeats, defeatEdge{
		fromIndex: r.idx, toIndex: target.idx, from: r.graph.rules[r.idx].Name,
		to:    r.graph.rules[target.idx].Name,
		force: f, support: support,
	})
	r.graph.touch()
}
