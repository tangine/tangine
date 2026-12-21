//ff:func feature=engine type=engine control=sequence
//ff:what TestLazySkipsRebuttalWhenWarrantFalse — tests lazy eval skips rebuttal when warrant is false
package tangine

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
	v, _, err := g.Evaluate(NewContext())
	if err != nil {
		t.Fatalf("unexpected error: %v", err)
	}
	if v != -1 {
		t.Fatalf("expected -1, got %v", v)
	}
	if rebuttalCalled {
		t.Error("rebuttal func should not be called when warrant is false")
	}
}
