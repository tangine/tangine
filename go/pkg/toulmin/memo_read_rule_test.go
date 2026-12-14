//ff:func feature=engine type=rule control=sequence
//ff:what MemoReadRule — named test rule: counts its runs and returns the float64 at ctx[input "key"]
package toulmin

// MemoReadRule counts each run in memoCalls and returns the float64 stored
// in ctx under the literal input "key", with that key as evidence.
func MemoReadRule(ctx Context, backing Backing) (float64, any) {
	memoCalls.Add(1)
	key, _ := backing.Get(ctx, "key")
	v, _ := ctx.Get(key.(string))
	f, _ := v.(float64)
	return f, key
}
