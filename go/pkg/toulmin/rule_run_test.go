//ff:func feature=engine type=engine control=sequence
//ff:what TestRuleRun — (*Rule).Run wires a non-nil sub-graph and rejects nil
package toulmin

import "testing"

// TestRuleRun covers both branches of (*Rule).Run: the normal path sets RunGraph and
// returns the receiver for chaining, and a nil sub-graph is a registration error.
func TestRuleRun(t *testing.T) {

	f1 := func(ctx Context, backing Backing) (float64, any) { return 1, nil }

	// normal: Run sets the node's RunGraph edge and returns the same *Rule.
	sub := NewGraph("sub")
	sub.Rule(f1)
	parent := NewGraph("parent")
	r := parent.Rule(f1)
	if got := r.Run(sub); got != r {
		t.Errorf("Run must return the receiver for chaining, got %v want %v", got, r)
	}
	if parent.rules[r.idx].RunGraph != sub {
		t.Errorf("Run must set RunGraph to the sub-graph, got %v", parent.rules[r.idx].RunGraph)
	}

	r.Run(nil)
	if _, _, err := parent.Run(NewContext()); err == nil {
		t.Error("Run(nil) must fail evaluation")
	}
}
