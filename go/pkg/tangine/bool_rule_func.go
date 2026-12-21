//ff:func feature=engine type=util control=sequence
//ff:what boolRuleFunc — wraps a deprecated bool rule func as a verdict rule func (true → +1, false → -1)
package tangine

// boolRuleFunc adapts a legacy func(Context, Backing)(bool, any) to the verdict
// signature: true maps to +1 (fully applies) and false maps to -1 (not applicable).
// Evidence is passed through unchanged.
//
// Deprecated: the (bool, any) rule form is kept only for compatibility and
// will be removed in the next cleanup. Write rules as
// func(Context, Backing) (float64, any), returning 1 for true and -1 for false.
func boolRuleFunc(f func(Context, Backing) (bool, any)) func(Context, Backing) (float64, any) {
	return func(ctx Context, backing Backing) (float64, any) {
		ok, evidence := f(ctx, backing)
		if ok {
			return 1.0, evidence
		}
		return -1.0, evidence
	}
}
