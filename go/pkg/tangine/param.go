//ff:type feature=engine type=model
//ff:what Param — one usage parameter: kebab-case name and Go type name
package tangine

// Param is one `in:` or `out:` entry of a Usage. Name "*" (only in `in:`)
// means any input name.
type Param struct {
	Name string
	Type string
}
