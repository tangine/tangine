//ff:func feature=engine type=engine control=sequence
//ff:what TestPanicRecover — tests that panicking warrant returns error instead of crashing
package tangine

import (
	"strings"
	"testing"
)

func TestPanicRecover(t *testing.T) {
	panicRule := func(ctx Context, backing Backing) (float64, any) {
		panic("test panic")
	}
	g := NewGraph("test")
	g.Rule(panicRule)
	_, results, err := g.evaluateRows(NewContext())
	if err == nil {
		t.Fatalf("expected error from panicking rule, got results: %+v", results)
	}
	if !strings.Contains(err.Error(), "panicked") {
		t.Errorf("expected panic error message, got: %v", err)
	}
}
