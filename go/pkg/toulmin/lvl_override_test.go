//ff:func feature=engine type=engine control=sequence
//ff:what lvlOverride — test helper: always-active counter rule with explicit Level override
package toulmin

func lvlOverride(ctx Context, backing Backing) (float64, any) { return 1, nil }
