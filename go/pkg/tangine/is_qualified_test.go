//ff:func feature=engine type=analyzer control=iteration dimension=1
//ff:what TestIsQualified — bare ident in own package, selector with qualifier, other shapes
package tangine

import (
	"go/parser"
	"testing"
)

func TestIsQualified(t *testing.T) {
	cases := []struct {
		src, qual string
		want      bool
	}{
		{"Context", "", true},
		{"Context", "t", false},
		{"t.Context", "t", true},
		{"u.Context", "t", false},
		{"t.Backing", "t", false},
		{"*t.Context", "t", false},
	}
	for _, c := range cases {
		e, err := parser.ParseExpr(c.src)
		if err != nil {
			t.Fatal(err)
		}
		if got := isQualified(e, c.qual, "Context"); got != c.want {
			t.Errorf("%q/%q: got %v", c.src, c.qual, got)
		}
	}
}
