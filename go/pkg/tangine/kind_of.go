//ff:func feature=engine type=util control=selection
//ff:what KindOf — classifies fn as a rule, a do, or invalid by its signature
package tangine

// KindOf reports whether fn is a rule, a do, or neither. The deprecated value
// form func(Context, Backing) (any, error) is KindInvalid. The deprecated rule
// form func(Context, Backing) (bool, any) is still KindRule until the next
// cleanup removes it; write rules as func(Context, Backing) (float64, any).
func KindOf(fn any) FuncKind {
	switch fn.(type) {
	case func(Context, Backing) (float64, any),
		func(Context, Backing) (bool, any): // Deprecated: use (float64, any); removed in the next cleanup.
		return KindRule
	case func(Context, Backing) error:
		return KindDo
	default:
		return KindInvalid
	}
}
