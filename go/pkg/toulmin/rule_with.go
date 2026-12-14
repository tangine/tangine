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
	oldID := meta.Name
	newID := ruleID(r.fn, meta.Backing)
	meta.Name = newID
	r.id = newID
	if role, ok := r.graph.roles[oldID]; ok {
		delete(r.graph.roles, oldID)
		r.graph.roles[newID] = role
	}
	for i := range r.graph.defeats {
		if r.graph.defeats[i].from == oldID {
			r.graph.defeats[i].from = newID
		}
		if r.graph.defeats[i].to == oldID {
			r.graph.defeats[i].to = newID
		}
	}
	for i := range r.graph.supersedes {
		if r.graph.supersedes[i].from == oldID {
			r.graph.supersedes[i].from = newID
		}
		if r.graph.supersedes[i].to == oldID {
			r.graph.supersedes[i].to = newID
		}
	}
	r.graph.touch()
	return r
}
