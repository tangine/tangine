//ff:func feature=engine type=model control=sequence
//ff:what InSpec.SpecName — "in:<name>", distinct from an OutSpec of the same name
package tangine

// SpecName returns "in:" + Name so an input never collides with an output.
func (s InSpec) SpecName() string { return "in:" + s.Name }
