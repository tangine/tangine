//ff:func feature=engine type=engine control=sequence
//ff:what Attacks — declares that this rule attacks the target rule (optional force, default 1)
package toulmin

import "fmt"

// Attacks declares a defeat edge: this rule attacks target.
// The optional force F in [0, 1] (default 1) scales the attack: a rebuttal
// (Counter or Rule attacker) adds F·(v+1)/2 to the target's denominator, and an
// exception (Except) multiplies the target's applicability by 1 − F·(v+1)/2.
// Evaluation reports an error if more than one force is given, or force is NaN or outside [0, 1].
func (r *Rule) Attacks(target *Rule, force ...float64) {
	if r == nil || r.graph == nil {
		if target != nil && target.graph != nil {
			target.graph.wiringErr = fmt.Errorf("toulmin: invalid edge source")
			target.graph.touch()
		}
		return
	}
	if target == nil || target.graph != r.graph {
		r.graph.wiringErr = fmt.Errorf("toulmin: attack target must belong to graph %q", r.graph.name)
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
		force: f,
	})
	r.graph.touch()
}
