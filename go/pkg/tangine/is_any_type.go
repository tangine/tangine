//ff:func feature=engine type=analyzer control=sequence
//ff:what isAnyType — reports whether e is `any` or an empty `interface{}`
package tangine

import "go/ast"

// isAnyType reports whether e is `any` or `interface{}`.
func isAnyType(e ast.Expr) bool {
	if isIdent(e, "any") {
		return true
	}
	it, ok := e.(*ast.InterfaceType)
	return ok && len(it.Methods.List) == 0
}
