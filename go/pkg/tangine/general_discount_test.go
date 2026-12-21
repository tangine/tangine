//ff:func feature=engine type=engine control=sequence
//ff:what generalDiscount — test helper: general discount (supersede target), always applies
package tangine

func generalDiscount(ctx Context, backing Backing) (float64, any) { return 1, nil }
