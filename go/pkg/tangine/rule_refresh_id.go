//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what refreshID — keep edges and registration identity aligned after rule modifiers
package tangine

func (r *Rule) refreshID() *Rule {
	meta := &r.graph.rules[r.idx]
	oldID := meta.Name
	newID := ruleID(r.fn, meta.Backing) + r.quantifier
	meta.Name = newID
	r.id = newID
	g := r.graph
	delete(g.roles, oldID)
	if len(g.roles)+1 < len(g.rules) {
		// Another registration may still have this ID while modifiers are chained.
		for i := range g.rules {
			if i < len(g.roleByIndex) && g.rules[i].Name == oldID {
				g.roles[oldID] = g.roleByIndex[i]
				break
			}
		}
	}
	if r.idx < len(g.roleByIndex) {
		g.roles[newID] = g.roleByIndex[r.idx]
	}
	for i := range r.graph.defeats {
		if r.graph.defeats[i].fromIndex == r.idx {
			r.graph.defeats[i].from = newID
		}
		if r.graph.defeats[i].toIndex == r.idx {
			r.graph.defeats[i].to = newID
		}
	}
	for i := range r.graph.supersedes {
		if r.graph.supersedes[i].fromIndex == r.idx {
			r.graph.supersedes[i].from = newID
		}
		if r.graph.supersedes[i].toIndex == r.idx {
			r.graph.supersedes[i].to = newID
		}
	}
	r.graph.touch()
	return r
}
