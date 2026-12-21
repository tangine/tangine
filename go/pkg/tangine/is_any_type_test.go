//ff:func feature=engine type=analyzer control=iteration dimension=1
//ff:what TestIsAnyType — any and interface{} true; non-empty interface and others false
package tangine

import (
	"go/parser"
	"testing"
)

func TestIsAnyType(t *testing.T) {
	cases := map[string]bool{"any": true, "interface{}": true, "interface{ M() }": false, "string": false}
	for src, want := range cases {
		e, err := parser.ParseExpr(src)
		if err != nil {
			t.Fatal(err)
		}
		if got := isAnyType(e); got != want {
			t.Errorf("%q: got %v", src, got)
		}
	}
}
