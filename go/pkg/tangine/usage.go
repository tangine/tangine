//ff:type feature=engine type=model
//ff:what Usage — parsed in/out parameter lists of a FuncEntry
package tangine

// Usage is the parsed form of FuncEntry.Usage, in source order.
type Usage struct {
	In  []Param
	Out []Param
}
