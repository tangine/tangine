//ff:func feature=engine type=engine control=sequence
//ff:what TestGraphWarrantOnly — tests graph verdict for single warrant
package tangine

import (
	"testing"
)

func TestGraphWarrantOnly(t *testing.T) {
	g := NewGraph("test")
	g.Rule(WarrantA)
	_, results, err := g.evaluateRows(NewContext(), EvalOption{Trace: true})
	if err != nil {
		t.Fatalf("unexpected error: %v", err)
	}
	if len(results) != 1 {
		t.Fatalf("expected 1 result, got %d", len(results))
	}
	if results[0].Verdict != 1.0 {
		t.Errorf("expected +1.0, got %f", results[0].Verdict)
	}
}
