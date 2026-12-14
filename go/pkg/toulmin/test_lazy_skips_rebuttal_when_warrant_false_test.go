//ff:func feature=engine type=engine control=sequence
//ff:what TestLazySkipsRebuttalWhenWarrantFalse — tests lazy eval skips rebuttal when warrant is false
package toulmin

import (
	"testing"
)

func TestLazySkipsRebuttalWhenWarrantFalse(t *testing.T) {
	rebuttalCalled := false
	falseWarrant := func(ctx Context, backing Backing) (float64, any) { return -1, nil }
	trackedRebuttal := func(ctx Context, backing Backing) (float64, any) {
		rebuttalCalled = true
		return 1, nil
	}
	g := NewGraph("test")
	w := g.Rule(falseWarrant)
	r := g.Counter(trackedRebuttal)
	r.Attacks(w)
	results, err := g.Evaluate(NewContext())
	if err != nil {
		t.Fatalf("unexpected error: %v", err)
	}
	if len(results) != 0 {
		t.Fatalf("expected 0 results (warrant false), got %d", len(results))
	}
	if rebuttalCalled {
		t.Error("rebuttal func should not be called when warrant is false")
	}
}
