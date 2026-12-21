//ff:func feature=engine type=rule control=sequence
//ff:what MemoCountedRule — named test rule that counts its runs and returns ctx["v"] with evidence ctx["ev"]
package tangine

// MemoCountedRule counts each run in memoCalls and returns the float64 at
// ctx["v"] (default +1) with ctx["ev"] as evidence.
func MemoCountedRule(ctx Context, backing Backing) (float64, any) {
	memoCalls.Add(1)
	v, _ := ctx.Get("v")
	ev, _ := ctx.Get("ev")
	if f, ok := v.(float64); ok {
		return f, ev
	}
	return 1, ev
}
