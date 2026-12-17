//ff:func feature=engine type=engine control=sequence
//ff:what TestRunComposeDiamond — two Active nodes sharing one sub-graph is a legal DAG (no cycle)
package toulmin

import "testing"

func TestRunComposeDiamond(t *testing.T) {
	subRuns := 0
	subRule := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	shared := NewGraph("shared")
	shared.Rule(subRule).RunOn(func(self TraceEntry, t Trace) error {
		subRuns++
		return nil
	})

	ruleX := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	ruleY := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	parent := NewGraph("parent")
	w := parent.Rule(ruleX).Run(shared)
	parent.Rule(ruleY).Run(shared).Attacks(w, 0.5)

	if _, _, err := parent.Run(NewContext()); err != nil {
		t.Fatalf("diamond DAG must be legal, got error: %v", err)
	}
	if subRuns != 2 {
		t.Errorf("shared sub-graph should Run once per Active node (2), got %d", subRuns)
	}
}
