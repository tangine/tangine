//ff:func feature=engine type=engine control=sequence
//ff:what lvlExcept — test helper: always-active except rule for Level integration
package tangine

func lvlExcept(ctx Context, backing Backing) (float64, any) { return 1, nil }
