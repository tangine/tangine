//ff:func feature=engine type=engine control=sequence
//ff:what Counter — registers a counter rule and returns its reference
package toulmin

// Counter registers a counter (rebuttal) rule in the graph and returns a *Rule reference.
// Use With() to add Backing and Qualifier() to set weight. fn is a
// func(Context, Backing) (float64, any); the (bool, any) form is deprecated and
// removed in the next cleanup.
func (g *Graph) Counter(fn any) *Rule {
	return g.register(fn, "counter", Defeasible)
}
