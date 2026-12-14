//ff:func feature=engine type=engine control=sequence
//ff:what exemptInternalIP — test helper: except active when context "ip_internal" is true
package toulmin

func exemptInternalIP(ctx Context, backing Backing) (float64, any) {
	v, _ := ctx.Get("ip_internal")
	if ok, _ := v.(bool); ok {
		return 1, "ip_internal"
	}
	return -1, "ip_internal"
}
