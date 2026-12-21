//ff:func feature=engine type=engine control=sequence
//ff:what blockIP — test helper: counter active when context "ip_blocked" is true
package tangine

func blockIP(ctx Context, backing Backing) (float64, any) {
	v, _ := ctx.Get("ip_blocked")
	if ok, _ := v.(bool); ok {
		return 1, "ip_blocked"
	}
	return -1, "ip_blocked"
}
