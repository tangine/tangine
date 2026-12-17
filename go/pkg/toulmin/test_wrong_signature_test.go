//ff:func feature=engine type=engine control=sequence
//ff:what TestWrongSignature — tests that Rule with wrong func signature fails evaluation
package toulmin

import (
	"strings"
	"testing"
)

func TestWrongSignature(t *testing.T) {
	g := NewGraph("test")
	g.Rule(func() {}).With(&testSpec{Value: "bad"})
	if _, _, err := g.Evaluate(NewContext()); err == nil || !strings.Contains(err.Error(), "fn must be func(Context, Backing)(float64, any)") {
		t.Fatalf("unexpected error: %v", err)
	}
}
