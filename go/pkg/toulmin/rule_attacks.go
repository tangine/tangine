//ff:func feature=engine type=engine control=sequence
//ff:what Attacks — declares an edge that inhibits the target
package toulmin

// Attacks inhibits target with the positive part of this rule's verdict.
// The optional force is in [0,1] and defaults to 1.
func (r *Rule) Attacks(target *Rule, force ...float64) {
	r.connect(target, false, force...)
}
