//ff:func feature=engine type=engine control=sequence
//ff:what Run — declares that this node Runs the sub-graph g when it is Active
package tangine

import "fmt"

// Run declares an execution edge: when this node is Active, g is Run (ctx flows down).
// It is the execution-composition counterpart of Attacks (which is a defeat edge).
// g must not be nil — a nil sub-graph is a registration error reported by evaluation.
func (r *Rule) Run(g *Graph) *Rule {
	if g == nil {
		r.graph.wiringErr = fmt.Errorf("tangine: Run requires a non-nil sub-graph")
		r.graph.touch()
		return r
	}
	r.graph.rules[r.idx].RunGraph = g
	return r
}
