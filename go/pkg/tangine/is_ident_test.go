//ff:func feature=engine type=analyzer control=sequence
//ff:what TestIsIdent — matching ident, other ident, and non-ident
package tangine

import (
	"go/ast"
	"testing"
)

func TestIsIdent(t *testing.T) {
	if !isIdent(ast.NewIdent("error"), "error") || isIdent(ast.NewIdent("x"), "error") || isIdent(&ast.StarExpr{}, "error") {
		t.Fatal("isIdent wrong")
	}
}
