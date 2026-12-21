//ff:func feature=engine type=util control=iteration dimension=1
//ff:what resolveSlice — resolves CtxRefs in a slice's elements into a copy (the slice itself when none change)
package tangine

// resolveSlice returns a copy of s with its elements resolved by
// resolveRefs (unresolved paths appended to *missing), or s itself
// (changed false) when no element contains a reference.
func resolveSlice(ctx Context, s []any, missing *[]string) (any, bool) {
	var out []any
	for i, e := range s {
		r, changed := resolveRefs(ctx, e, missing)
		if changed && out == nil {
			out = append(make([]any, 0, len(s)), s...)
		}
		if out != nil {
			out[i] = r
		}
	}
	if out == nil {
		return s, false
	}
	return out, true
}
