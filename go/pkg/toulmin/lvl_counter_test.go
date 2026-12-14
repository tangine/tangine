//ff:func feature=engine type=engine control=sequence
//ff:what lvlCounter — test helper: always-active counter rule for Level integration
package toulmin

func lvlCounter(ctx Context, backing Backing) (float64, any) { return 1, nil }
