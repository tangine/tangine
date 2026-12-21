//ff:func feature=engine type=engine control=sequence
//ff:what TestPanicRecoverRebuttal — tests that panicking rebuttal returns error
package tangine

import (
	"strings"
	"testing"
)

func TestPanicRecoverRebuttal(t *testing.T) {
	panicRebuttal := func(ctx Context, backing Backing) (float64, any) {
		panic("unexpected")
	}
	g := NewGraph("test")
	w := g.Rule(WarrantA)
	r := g.Counter(panicRebuttal)
	r.Attacks(w)
	_, results, err := g.evaluateRows(NewContext())
	if err == nil {
		t.Fatalf("expected error from panicking rebuttal, got results: %+v", results)
	}
	if !strings.Contains(err.Error(), "panicked") {
		t.Errorf("expected panic error message, got: %v", err)
	}
}
