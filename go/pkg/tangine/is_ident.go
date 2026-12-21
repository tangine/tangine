//ff:func feature=engine type=analyzer control=sequence
//ff:what isIdent — reports whether e is the identifier name
package tangine

import "go/ast"

// isIdent reports whether e is the identifier name.
func isIdent(e ast.Expr, name string) bool {
	id, ok := e.(*ast.Ident)
	return ok && id.Name == name
}
