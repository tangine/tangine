//ff:func feature=engine type=engine control=sequence
//ff:what authenticate — test helper: warrant active when context "authenticated" is true
package tangine

func authenticate(ctx Context, backing Backing) (float64, any) {
	v, _ := ctx.Get("authenticated")
	if ok, _ := v.(bool); ok {
		return 1, "authenticated"
	}
	return -1, "authenticated"
}
