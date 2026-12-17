//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestRecursiveRebuttal — terminal and embedded fixed points, trace, Run and plan isolation
package toulmin

import (
	"math"
	"strings"
	"testing"
)

func TestRecursiveRebuttal(t *testing.T) {
	g := NewGraph("mutual")
	a, b := g.Rule(WarrantA), g.Rule(RebuttalB)
	a.Attacks(b)
	b.Attacks(a)
	want := math.Sqrt(5) - 2
	opt := EvalOption{Method: Recursive}
	ctx := NewContext()
	if _, _, err := g.Evaluate(ctx, opt); err == nil {
		t.Fatal("terminal cycle accepted")
	}
	root := g.Rule(func(Context, Backing) (float64, any) { return 1, "advance" })
	if _, _, err := g.Evaluate(ctx, opt); err == nil {
		t.Fatal("disconnected cycle accepted")
	}
	a.Attacks(root, .5)
	expected := 2/(1+.5*(want+1)/2) - 1
	for _, trace := range []bool{false, true} {
		if _, _, err := g.Evaluate(ctx); err == nil {
			t.Fatal("default accepted cycle")
		}
		opt.Trace = trace
		v, e, err := g.Evaluate(ctx, opt)
		if err != nil || e != "advance" || math.Abs(v-expected) > 1e-11 {
			t.Fatal(v, e, err)
		}
	}
	v, ev, entries, err := g.EvaluateTrace(ctx, opt)
	if err != nil || len(entries) != 3 || ev != "advance" || math.Abs(v-expected) > 1e-11 || math.Abs(entries[1].Verdict-want) > 1e-11 || math.Abs(entries[2].Verdict-want) > 1e-11 {
		t.Fatal(entries, err)
	}
	r, tr, err := g.Run(ctx, opt)
	if err != nil || len(r) != 1 || len(tr.All()) != 3 || math.Abs(r[0].Verdict-v) > 1e-11 {
		t.Fatal(r, err)
	}
	opt.N = 5
	if _, _, err := g.Evaluate(ctx, opt); err == nil || !strings.Contains(err.Error(), "did not converge") {
		t.Fatalf("expected convergence failure: %v", err)
	}
	if stored, ok := readRef(ctx, []string{"judgments", "mutual", "verdict"}); !ok || stored != v {
		t.Fatal(stored)
	}
}
