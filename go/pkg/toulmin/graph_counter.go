//ff:func feature=engine type=engine control=sequence
//ff:what Counter — registers a counter rule and returns its reference
package toulmin

// Counter registers a counter (rebuttal) rule in the graph and returns a *Rule reference.
// Use With() to add Backing and Qualifier() to set weight. fn is a
// func(Context, Backing) (float64, any); the (bool, any) form is deprecated and
// removed in the next cleanup.
func (g *Graph) Counter(fn any) *Rule {
	wrapped := toRuleFunc(fn)
	id := ruleID(fn, nil)
	if _, exists := g.roles[id]; exists {
		panic("toulmin: duplicate rule registration: " + id)
	}
	idx := len(g.rules)
	g.rules = append(g.rules, RuleMeta{
		Name:      id,
		Qualifier: 1.0,
		Strength:  Defeasible,
		Fn:        wrapped,
		memoKey:   memoKeyOf(fn),
	})
	g.roles[id] = "counter"
	g.touch()
	return &Rule{id: id, graph: g, idx: idx, fn: fn}
}
