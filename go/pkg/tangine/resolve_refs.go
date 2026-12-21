//ff:func feature=engine type=util control=selection
//ff:what resolveRefs — replaces every CtxRef inside v with its current ctx value, copying only what changes and listing unresolved paths
package tangine

import "strings"

// resolveRefs returns v with each CtxRef (at the top, or nested in
// map[string]any and []any) replaced by its value in ctx. An absent
// reference becomes nil and its path ("a.b") is appended to *missing. Maps
// and slices that contain a reference are copied; v itself is never
// modified, and changed reports whether anything was replaced.
func resolveRefs(ctx Context, v any, missing *[]string) (out any, changed bool) {
	switch x := v.(type) {
	case CtxRef:
		r, ok := readRef(ctx, x.Path)
		if !ok {
			*missing = append(*missing, strings.Join(x.Path, "."))
		}
		return r, true
	case map[string]any:
		return resolveMap(ctx, x, missing)
	case []any:
		return resolveSlice(ctx, x, missing)
	default:
		return v, false
	}
}
