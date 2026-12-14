//ff:func feature=engine type=analyzer control=iteration dimension=1
//ff:what TestIsRuleDoSignature — rule/do shapes accepted; wrong params or results rejected
package toulmin

import (
	"go/ast"
	"go/parser"
	"testing"
)

func TestIsRuleDoSignature(t *testing.T) {
	cases := map[string]bool{
		"func(c T.Context, s T.Specs) error":                       false,
		"func(c T.Context, s T.Backing) error":                     true,
		"func(T.Context, T.Backing) (float64, any)":                true,
		"func(c T.Context, s T.Backing) (ok bool, ev interface{})": true,
		"func(c T.Context, s T.Backing) (any, error)":              false,
		"func(c T.Context, s T.Backing) (float64, string)":         false,
		"func(c T.Context, s T.Backing)":                           false,
		"func(c T.Context, s T.Backing) (a, b, c int)":             false,
		"func(c T.Context, s T.Backing) int":                       false,
		"func(c T.Context) error":                                  false,
		"func(c T.Backing, s T.Context) error":                     false,
		"func(c T.Context, s X.Backing) error":                     false,
	}
	for src, want := range cases {
		e, err := parser.ParseExpr(src)
		if err != nil {
			t.Fatalf("%q: %v", src, err)
		}
		if got := isRuleDoSignature(e.(*ast.FuncType), "T"); got != want {
			t.Errorf("%q: got %v want %v", src, got, want)
		}
	}
}
