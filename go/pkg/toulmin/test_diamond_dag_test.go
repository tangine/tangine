//ff:func feature=engine type=engine control=sequence
//ff:what TestDiamondDAG — tests verdict memoization on diamond DAG
package toulmin

import (
	"testing"
)

func TestDiamondDAG(t *testing.T) {
	w := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	r1 := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	r2 := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	d := func(ctx Context, backing Backing) (float64, any) { return 1, nil }

	g := NewGraph("test")
	warrant := g.Rule(w)
	rebuttal1 := g.Counter(r1)
	rebuttal2 := g.Counter(r2)
	defeater := g.Except(d)

	rebuttal1.Attacks(warrant)
	rebuttal2.Attacks(warrant)
	defeater.Attacks(rebuttal1)
	defeater.Attacks(rebuttal2)

	_, results, err := g.evaluateRows(NewContext())
	if err != nil {
		t.Fatal(err)
	}
	if len(results) != 1 {
		t.Fatalf("expected 1, got %d", len(results))
	}
	// The defeater gates both rebuttals to -1 (applicability 0), so neither weighs on the
	// warrant: 1.0 (was 0.0 when the defeater sat in the rebuttals' denominators).
	if results[0].Verdict != 1.0 {
		t.Errorf("expected 1.0, got %f", results[0].Verdict)
	}
}
