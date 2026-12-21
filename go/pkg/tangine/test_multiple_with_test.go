//ff:func feature=engine type=engine control=sequence
//ff:what TestMultipleWith — tests chained With calls accumulate backing
package tangine

import (
	"testing"
)

func TestMultipleWith(t *testing.T) {
	fn := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	g := NewGraph("test")
	g.Rule(fn).With(&testSpec{Value: "a"}).With(&testSpec{Value: "b"})
	_, results, err := g.evaluateRows(NewContext(), EvalOption{Trace: true})
	if err != nil {
		t.Fatal(err)
	}
	if len(results) != 1 {
		t.Fatalf("expected 1, got %d", len(results))
	}
	if len(results[0].Trace[0].Backing) != 2 {
		t.Errorf("expected 2 backing, got %d", len(results[0].Trace[0].Backing))
	}
}
