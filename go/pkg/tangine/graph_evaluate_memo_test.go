//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestGraphEvaluateMemo — one run per rule+backing across graphs and evaluations; Set, other backing, plain ctx and panics run again
package tangine

import "testing"

func TestGraphEvaluateMemo(t *testing.T) {
	ctx := NewContext()
	ctx.Set("v", 0.5)
	g1, g2 := NewGraph("a"), NewGraph("b")
	g1.Rule(MemoCountedRule).With(InSpec{Name: "k", Value: "1"})
	w := g2.Rule(MemoCountedRule).With(InSpec{Name: "k", Value: "1"})
	g2.Rule(MemoCountedBoolRule).Attacks(w)
	memoCalls.Store(0)
	for i := 0; i < 3; i++ {
		if _, _, err := g1.Evaluate(ctx); err != nil {
			t.Fatal(err)
		}
		if _, _, err := g2.Evaluate(ctx, EvalOption{Trace: true}); err != nil {
			t.Fatal(err)
		}
	}
	if n := memoCalls.Load(); n != 2 {
		t.Fatalf("want 2 runs (counted rule once, bool rule once), got %d", n)
	}
	ctx.Set("v", 0.25)
	_, r, _ := g1.evaluateRows(ctx)
	if memoCalls.Load() != 3 || r[0].Verdict != 0.25 {
		t.Fatalf("Set must recompute: runs %d verdict %v", memoCalls.Load(), r[0].Verdict)
	}
	g3 := NewGraph("c")
	g3.Rule(MemoCountedRule).With(InSpec{Name: "k", Value: "2"})
	g3.Evaluate(ctx)
	plain := plainContext{m: map[string]any{}}
	g3.Evaluate(plain)
	g3.Evaluate(plain)
	if memoCalls.Load() != 6 {
		t.Fatalf("other backing and plain ctx must run: %d", memoCalls.Load())
	}
	gp := NewGraph("p")
	gp.Rule(MemoPanicRule)
	_, _, err1 := gp.Evaluate(ctx)
	_, _, err2 := gp.Evaluate(ctx)
	if err1 == nil || err2 == nil || memoCalls.Load() != 8 {
		t.Fatalf("a panicking rule must run (and fail) each time: %v %v %d", err1, err2, memoCalls.Load())
	}
}
