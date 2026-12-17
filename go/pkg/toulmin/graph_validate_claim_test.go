//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestValidateClaim — reject ambiguous DAGs before side effects and revalidate mutations
package toulmin

import "testing"

func TestValidateClaim(t *testing.T) {
	calls := 0
	yes := func(Context, Backing) (float64, any) { calls++; return 1, "claim" }
	no := func(Context, Backing) (float64, any) { calls++; return -1, "inactive" }
	ctx := NewContext()
	g := NewGraph("decision")
	a, b := g.Rule(yes), g.Rule(no)
	if _, _, err := g.Evaluate(ctx); err == nil {
		t.Fatal("independent claims accepted")
	}
	c := g.Counter(func(Context, Backing) (float64, any) { calls++; return 1, "shared" })
	c.Attacks(a)
	c.Attacks(b)
	for _, opt := range []EvalOption{{}, {Trace: true}, {Method: Recursive}} {
		if _, _, err := g.Evaluate(ctx, opt); err == nil {
			t.Fatal("shared attacker hid two claims")
		}
		if _, _, _, err := g.EvaluateTrace(ctx, opt); err == nil {
			t.Fatal("trace accepted two claims")
		}
		if _, _, err := g.Run(ctx, opt); err == nil {
			t.Fatal("Run accepted two claims")
		}
	}
	if _, ok := ctx.Get("judgments"); ok || calls != 0 {
		t.Fatal("invalid graph changed context or executed rules")
	}
	b.Attacks(a)
	v, ev, tr, err := g.EvaluateTrace(ctx)
	if err != nil || v != 0 || ev != "claim" || len(tr) != 3 {
		t.Fatalf("rewired: %v %v %v %v", v, ev, tr, err)
	}
	g.Rule(func(Context, Backing) (float64, any) { calls++; return 1, nil })
	if _, _, err := g.Evaluate(ctx); err == nil {
		t.Fatal("cached plan accepted a new claim")
	}
	if prior, ok := readRef(ctx, []string{"judgments", "decision", "verdict"}); !ok || prior != 0.0 {
		t.Fatal("lost valid judgment")
	}
	other := NewGraph("other")
	other.Rule(yes).Attacks(a)
	if _, _, err := other.Evaluate(ctx); err == nil {
		t.Fatal("cross-graph attack accepted")
	}
}
