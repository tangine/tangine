//ff:func feature=engine type=engine control=sequence
//ff:what Except — registers an exception rule and returns its reference
package toulmin

// Except registers an exception (defeater) rule in the graph and returns a *Rule reference.
// Use With() to add Backing and Qualifier() to set weight. fn is a
// func(Context, Backing) (float64, any); the (bool, any) form is deprecated and
// removed in the next cleanup.
func (g *Graph) Except(fn any) *Rule {
	return g.register(fn, "except", Defeater)
}
