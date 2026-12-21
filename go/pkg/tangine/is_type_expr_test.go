//ff:func feature=engine type=validator control=iteration dimension=1
//ff:what TestIsTypeExpr — type-shaped expressions true, values false
package tangine

import (
	"go/parser"
	"testing"
)

func TestIsTypeExpr(t *testing.T) {
	cases := map[string]bool{
		"int64": true, "time.Time": true, "*T": true, "[]byte": true, "[2]int": true,
		"map[string]any": true, "chan int": true, "func() error": true, "interface{}": true,
		"struct{}": true, "List[int]": true, "Pair[int, string]": true,
		"1": false, "a + b": false, "f()": false,
	}
	for src, want := range cases {
		e, err := parser.ParseExpr(src)
		if err != nil {
			t.Fatalf("%q: %v", src, err)
		}
		if got := isTypeExpr(e); got != want {
			t.Errorf("%q: got %v want %v", src, got, want)
		}
	}
}
