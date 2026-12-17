//ff:func feature=engine type=engine control=sequence
//ff:what Rule — registers a rule and returns its reference
package toulmin

// Rule registers a rule in the graph and returns a *Rule reference.
// Use With() to add Backing and Qualifier() to set weight. fn is a
// func(Context, Backing) (float64, any); the (bool, any) form is deprecated and
// removed in the next cleanup.
func (g *Graph) Rule(fn any) *Rule {
	return g.register(fn, "rule", Defeasible)
}
