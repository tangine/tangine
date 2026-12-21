//ff:func feature=engine type=util control=iteration dimension=1
//ff:what readRef — reads a CtxRef path from the Context (first step a ctx key, then map keys or struct fields)
package tangine

// readRef returns the value at path in ctx, walking every step after the
// first with stepInto. An empty path or an absent step yields (nil, false).
func readRef(ctx Context, path []string) (any, bool) {
	if len(path) == 0 {
		return nil, false
	}
	v, ok := ctx.Get(path[0])
	for _, step := range path[1:] {
		if !ok {
			return nil, false
		}
		v, ok = stepInto(v, step)
	}
	return v, ok
}
