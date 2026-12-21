//ff:func feature=engine type=analyzer control=selection
//ff:what isQualified — reports whether e names qual.name (or bare name when qual is "")
package tangine

import "go/ast"

// isQualified reports whether e is qual.name, or the bare identifier name
// when qual is "".
func isQualified(e ast.Expr, qual, name string) bool {
	switch t := e.(type) {
	case *ast.Ident:
		return qual == "" && t.Name == name
	case *ast.SelectorExpr:
		return isIdent(t.X, qual) && t.Sel.Name == name
	default:
		return false
	}
}
