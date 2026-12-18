//ff:func feature=engine type=engine control=sequence
//ff:what Supports — declares an edge that excites the target
package toulmin

// Supports excites target with the positive part of this rule's verdict.
// The optional force is in [0,1] and defaults to 1.
func (r *Rule) Supports(target *Rule, force ...float64) {
	r.connect(target, true, force...)
}
