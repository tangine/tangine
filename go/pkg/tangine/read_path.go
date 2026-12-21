//ff:func feature=engine type=util control=sequence
//ff:what readPath — reads ctx[a] or ctx[a][b] (map key or struct field) from a Context
package tangine

// readPath reads path[0] from ctx and, for a second step, walks into it: a
// map[string]any by key, a struct (or pointer to one) by exported field —
// exact name first, then case-insensitive (same as the tangdown rule-side walk).
func readPath(ctx Context, path []string) (any, bool) {
	v, ok := ctx.Get(path[0])
	if !ok || len(path) == 1 {
		return v, ok
	}
	return stepInto(v, path[1])
}
