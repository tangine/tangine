//ff:func feature=engine type=engine control=sequence
//ff:what With — adds a Spec to this rule (additive, supports chaining)
package toulmin

// With adds a Spec to the rule and returns the rule for chaining.
// Multiple With() calls compose backing. Updates ruleID.
func (r *Rule) With(spec Spec) *Rule {
	if err := validateSpec(spec); err != nil {
		panic("toulmin: " + err.Error())
	}
	meta := &r.graph.rules[r.idx]
	meta.Backing = append(meta.Backing, spec)
	return r.refreshID()
}
