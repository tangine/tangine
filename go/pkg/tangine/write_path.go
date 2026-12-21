//ff:func feature=engine type=util control=selection
//ff:what writePath — sets ctx[a], or ctx[a][b] copy-on-write into a map[string]any
package tangine

import "fmt"

// writePath sets ctx[path[0]] = v, or for two steps replaces ctx[a] with a
// copy of its map[string]any that has b = v (a new map when a is absent or
// nil). Any other value at a is an error. path must already be validated.
func writePath(ctx Context, path []string, v any) error {
	if len(path) == 1 {
		ctx.Set(path[0], v)
		return nil
	}
	cur, _ := ctx.Get(path[0])
	switch m := cur.(type) {
	case nil:
		ctx.Set(path[0], map[string]any{path[1]: v})
		return nil
	case map[string]any:
		next := make(map[string]any, len(m)+1)
		for k, x := range m {
			next[k] = x
		}
		next[path[1]] = v
		ctx.Set(path[0], next)
		return nil
	default:
		return fmt.Errorf("tangine: cannot write %s[%q]: ctx[%q] is %T, not map[string]any", path[0], path[1], path[0], cur)
	}
}
