//ff:func feature=engine type=analyzer control=iteration dimension=1
//ff:what fieldTypes — expands a field list into one type expression per parameter or result
package tangine

import "go/ast"

// fieldTypes returns one type expression per declared parameter/result,
// repeating a type for grouped names (a, b T). A nil list yields nil.
func fieldTypes(fl *ast.FieldList) []ast.Expr {
	if fl == nil {
		return nil
	}
	var out []ast.Expr
	for _, f := range fl.List {
		n := len(f.Names)
		if n == 0 {
			n = 1
		}
		for i := 0; i < n; i++ {
			out = append(out, f.Type)
		}
	}
	return out
}
