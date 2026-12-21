//ff:func feature=engine type=engine control=sequence
//ff:what TestSpecSameFunc — tests same func with different backing creates separate rules
package tangine

import (
	"testing"
)

func TestSpecSameFunc(t *testing.T) {
	isInRole := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	g := NewGraph("test")
	root := g.Rule(isInRole).With(&testSpec{Value: "admin"})
	g.Rule(isInRole).With(&testSpec{Value: "editor"}).Attacks(root)
	_, results, err := g.evaluateRows(NewContext())
	if err != nil {
		t.Fatalf("unexpected error: %v", err)
	}
	if len(results) != 1 || results[0].Verdict != 0 {
		t.Fatalf("expected a tied claim (same func, different backing), got %d", len(results))
	}
}
