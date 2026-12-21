//ff:func feature=engine type=validator control=selection
//ff:what isTypeExpr — reports whether a parsed expression has the shape of a Go type
package tangine

import "go/ast"

// isTypeExpr reports whether e is a type-shaped expression (named, qualified,
// pointer, slice/array, map, chan, func, interface, struct, or generic).
func isTypeExpr(e ast.Expr) bool {
	switch e.(type) {
	case *ast.Ident, *ast.SelectorExpr, *ast.StarExpr, *ast.ArrayType, *ast.MapType,
		*ast.ChanType, *ast.FuncType, *ast.InterfaceType, *ast.StructType,
		*ast.IndexExpr, *ast.IndexListExpr:
		return true
	default:
		return false
	}
}
