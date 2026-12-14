//ff:func feature=engine type=rule control=sequence
//ff:what MemoPanicRule — named test rule that counts its runs and panics
package toulmin

// MemoPanicRule counts each run in memoCalls and panics.
func MemoPanicRule(ctx Context, backing Backing) (float64, any) {
	memoCalls.Add(1)
	panic("boom")
}
