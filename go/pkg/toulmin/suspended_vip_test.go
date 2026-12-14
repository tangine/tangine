//ff:func feature=engine type=engine control=sequence
//ff:what suspendedVIP — test helper: suspended-VIP exception against vipDiscount, always applies
package toulmin

func suspendedVIP(ctx Context, backing Backing) (float64, any) { return 1, nil }
