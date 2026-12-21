//ff:func feature=engine type=engine control=sequence
//ff:what TestSpecInTrace — tests that spec value appears in trace entry
package tangine

import (
	"testing"
)

func TestSpecInTrace(t *testing.T) {
	isInRole := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	g := NewGraph("test")
	g.Rule(isInRole).With(&testSpec{Value: "admin"})
	_, results, err := g.evaluateRows(NewContext(), EvalOption{Trace: true})
	if err != nil {
		t.Fatalf("unexpected error: %v", err)
	}
	b, ok := results[0].Trace[0].Backing[0].(*testSpec)
	if !ok || b.Value != "admin" {
		t.Errorf("expected spec with value 'admin', got %v", results[0].Trace[0].Backing[0])
	}
}
