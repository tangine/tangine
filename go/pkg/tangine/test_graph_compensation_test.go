//ff:func feature=engine type=engine control=sequence
//ff:what TestGraphCompensation — tests graph verdict with compensation chain
package tangine

import (
	"math"
	"testing"
)

func TestGraphCompensation(t *testing.T) {
	g := NewGraph("test")
	w := g.Rule(WarrantA)
	r := g.Counter(RebuttalB)
	d := g.Except(DefeaterC)
	r.Attacks(w)
	d.Attacks(r)
	_, results, err := g.evaluateRows(NewContext(), EvalOption{Trace: true})
	if err != nil {
		t.Fatalf("unexpected error: %v", err)
	}
	if len(results) != 1 {
		t.Fatalf("expected 1 result, got %d", len(results))
	}
	// Except gates the rebuttal's applicability to 0 (verdict -1): full compensation,
	// warrant = 1.0 (was 1/3 when Except sat in the rebuttal's denominator).
	expected := 1.0
	if math.Abs(results[0].Verdict-expected) > 0.001 {
		t.Errorf("expected ≈%f, got %f", expected, results[0].Verdict)
	}
}
