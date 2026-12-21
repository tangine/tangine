//ff:type feature=engine type=model
//ff:what Registry — a package's callable rule/do functions keyed by Go function name
package tangine

// Registry lists the rule and do functions a package exposes to TANGDOWN, keyed
// by the Go function name. Every package exports exactly one, named Funcs.
//
//	var Funcs = tangine.Registry{"Sum": {Fn: Sum, Usage: "in:\n  list: \"[]map[string]any\"\nout:\n  total: int64\n"}}
type Registry map[string]FuncEntry
