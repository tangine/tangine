//ff:func feature=engine type=model control=sequence
//ff:what OutSpec.SpecName — "out:<name>", distinct from an InSpec of the same name
package tangine

// SpecName returns "out:" + Name so an output never collides with an input.
func (s OutSpec) SpecName() string { return "out:" + s.Name }
