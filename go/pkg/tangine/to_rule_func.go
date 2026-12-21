//ff:func feature=engine type=util control=selection
//ff:what toRuleFunc — converts fn (any) to a verdict-returning rule func
package tangine

// toRuleFunc accepts fn as any and returns the rule func.
// Supports func(Context, Backing)(float64, any) as-is, and the deprecated
// func(Context, Backing)(bool, any) wrapped so that true → +1 and false → -1
// (removed in the next cleanup). Returns nil for nil functions or unsupported signatures.
func toRuleFunc(fn any) func(Context, Backing) (float64, any) {
	switch f := fn.(type) {
	case func(Context, Backing) (float64, any):
		return f
	case func(Context, Backing) (bool, any): // Deprecated: use (float64, any); removed in the next cleanup.
		if f == nil {
			return nil
		}
		return boolRuleFunc(f)
	default:
		return nil
	}
}
