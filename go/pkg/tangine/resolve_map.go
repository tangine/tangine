//ff:func feature=engine type=util control=iteration dimension=1
//ff:what resolveMap — resolves CtxRefs in a map's values into a copy (the map itself when none change)
package tangine

// resolveMap returns a copy of m with its values resolved by resolveRefs
// (unresolved paths appended to *missing), or m itself (changed false) when
// no value contains a reference.
func resolveMap(ctx Context, m map[string]any, missing *[]string) (any, bool) {
	var out map[string]any
	for k, e := range m {
		r, changed := resolveRefs(ctx, e, missing)
		if changed && out == nil {
			out = make(map[string]any, len(m))
		}
		if changed {
			out[k] = r
		}
	}
	if out == nil {
		return m, false
	}
	for k, e := range m {
		if _, done := out[k]; !done {
			out[k] = e
		}
	}
	return out, true
}
