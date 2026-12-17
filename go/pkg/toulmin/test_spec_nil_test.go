//ff:func feature=engine type=engine control=sequence
//ff:what TestSpecNil — tests that nil backing appears as nil in trace
package toulmin

import (
	"testing"
)

func TestSpecNil(t *testing.T) {
	g := NewGraph("test")
	g.Rule(WarrantA)
	_, results, err := g.evaluateRows(NewContext(), EvalOption{Trace: true})
	if err != nil {
		t.Fatalf("unexpected error: %v", err)
	}
	if len(results[0].Trace[0].Backing) != 0 {
		t.Errorf("expected backing nil, got %v", results[0].Trace[0].Backing)
	}
}
