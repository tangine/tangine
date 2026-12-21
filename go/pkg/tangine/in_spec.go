//ff:type feature=engine type=model
//ff:what InSpec — a do/rule input: a name bound to a ctx path (1–2 steps) or a literal value
package tangine

// InSpec passes one named input to a rule or do. When Path is set (1 or 2
// steps) the value is read from the Context at call time; otherwise Value is
// the literal (string, or int64 for numbers). Generated code writes e.g.
//
//	tangine.InSpec{Name: "list", Path: []string{"exam-list"}}
//	tangine.InSpec{Name: "key", Value: "money"}
type InSpec struct {
	Name  string
	Path  []string
	Value any
}
