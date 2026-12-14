//ff:func feature=engine type=engine control=sequence
//ff:what vipDiscount — test helper: VIP discount (superseder), always applies
package toulmin

func vipDiscount(ctx Context, backing Backing) (float64, any) { return 1, nil }
