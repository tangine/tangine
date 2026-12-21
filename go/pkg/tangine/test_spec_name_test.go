//ff:func feature=engine type=model control=sequence
//ff:what testSpec.SpecName — returns type identifier for test spec
package tangine

func (b *testSpec) SpecName() string { return "testSpec" }
