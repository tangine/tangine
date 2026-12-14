//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what refreshID — keep edges and registration identity aligned after rule modifiers
package toulmin

func (r *Rule) refreshID() *Rule {
	meta := &r.graph.rules[r.idx]
	oldID := meta.Name
	newID := ruleID(r.fn, meta.Backing) + r.quantifier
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
