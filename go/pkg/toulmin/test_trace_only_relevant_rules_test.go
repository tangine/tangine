//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestTraceOnlyRelevantRules — tests that trace contains only rules relevant to each warrant
package toulmin

import (
	"testing"
)

func TestTraceOnlyRelevantRules(t *testing.T) {
	warrantX := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	unrelatedDefeater := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	g := NewGraph("test")
	wA := g.Rule(WarrantA)
	other := NewGraph("other")
	wX := other.Rule(warrantX)
	ud := other.Except(unrelatedDefeater)
	rB := g.Counter(RebuttalB)
	rB.Attacks(wA)
	ud.Attacks(wX)
	_, results, err := g.evaluateRows(NewContext(), EvalOption{Trace: true})
	if err != nil {
		t.Fatalf("unexpected error: %v", err)
	}
	if _, _, err := other.Evaluate(NewContext()); err != nil {
		t.Fatal(err)
	}
	if len(results) != 1 {
		t.Fatalf("expected 1 result, got %d", len(results))
	}
	traceA := results[0].Trace
	for _, te := range traceA {
		if te.Name != "WarrantA" && te.Name != "RebuttalB" {
			t.Errorf("WarrantA trace contains unrelated rule: %s", te.Name)
		}
	}
}
