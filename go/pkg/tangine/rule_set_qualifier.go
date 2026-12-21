//ff:func feature=engine type=engine control=sequence
//ff:what Qualifier — sets the qualifier weight for this rule
package tangine

import "math"

// Qualifier sets the rule's confidence weight [0.0, 1.0] and returns the rule for chaining.
// Panics if q is NaN or outside [0.0, 1.0].
func (r *Rule) Qualifier(q float64) *Rule {
	if math.IsNaN(q) || q < 0.0 || q > 1.0 {
		panic("tangine: qualifier must be between 0.0 and 1.0")
	}
	r.graph.rules[r.idx].Qualifier = q
	r.graph.touch()
	return r
}
