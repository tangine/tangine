//ff:func feature=engine type=engine control=sequence
//ff:what TestRunCycleError — Run propagates the evaluation error from a circular defeat graph
package toulmin

import "testing"

func TestRunCycleError(t *testing.T) {
	cycleA := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	cycleB := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	g := NewGraph("cycle")
	a := g.Rule(cycleA)
	b := g.Counter(cycleB)
	b.Attacks(a)
	a.Attacks(b)

	results, view, err := g.Run(NewContext())
	if err == nil {
		t.Fatal("expected error for circular defeat graph")
	}
	if results != nil || view.All() != nil {
		t.Errorf("on evaluate error Run must return nil results and an empty view, got results=%v view=%v", results, view.All())
	}
}
