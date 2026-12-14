//ff:type feature=engine type=model
//ff:what FuncEntry — one registered function and its YAML usage (in/out names and Go types)
package toulmin

// FuncEntry is one Registry entry. Fn is a rule
// (func(Context, Backing) (float64, any); the (bool, any) form is deprecated and
// removed in the next cleanup) or a do
// (func(Context, Backing) error). Usage is YAML with optional `in:` and `out:`
// maps from a kebab-case name to a Go type name (rules have no `out:`); `in:`
// may instead hold the single wildcard `"*": T` (any input names).
type FuncEntry struct {
	Fn    any
	Usage string
}
