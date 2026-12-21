//ff:func feature=engine type=analyzer control=sequence
//ff:what TestFieldTypes — nil list, unnamed, and grouped names expand to one type each
package tangine

import (
	"go/ast"
	"go/parser"
	"testing"
)

func TestFieldTypes(t *testing.T) {
	if fieldTypes(nil) != nil {
		t.Fatal("nil list must give nil")
	}
	e, err := parser.ParseExpr("func(a, b int) (string, error)")
	if err != nil {
		t.Fatal(err)
	}
	ft := e.(*ast.FuncType)
	if got := fieldTypes(ft.Params); len(got) != 2 || !isIdent(got[1], "int") {
		t.Fatalf("params: %v", got)
	}
	if got := fieldTypes(ft.Results); len(got) != 2 || !isIdent(got[1], "error") {
		t.Fatalf("results: %v", got)
	}
}
