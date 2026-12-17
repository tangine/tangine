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
	for _, trace := range []bool{false, true} {
		if _, _, err := g.Evaluate(NewContext()); err == nil {
			t.Fatal("default accepted cycle")
		}
		opt.Trace = trace
		_, r, err := g.evaluateRows(NewContext(), opt)
		if err != nil || len(r) != 2 || math.Abs(r[0].Verdict-want) > 1e-11 || math.Abs(r[1].Verdict-want) > 1e-11 {
			t.Fatalf("%+v %v", r, err)
		}
		if trace && len(r[0].Trace) != 2 {
			t.Fatal(r[0].Trace)
		}
	}
	r, tr, err := g.Run(NewContext(), opt)
	if err != nil || len(r) != 2 || len(tr.All()) != 2 {
		t.Fatalf("%+v %v", r, err)
	}
	opt.N = 5
	if _, _, err := g.Evaluate(NewContext(), opt); err == nil || !strings.Contains(err.Error(), "did not converge") {
		t.Fatalf("expected convergence failure: %v", err)
	}
	opt.N = 1
	c := g.Rule(func(Context, Backing) (float64, any) { return 1, nil })
	a.Attacks(c, 0.5)
	_, r, err = g.evaluateRows(NewContext(), opt)
	if err != nil || len(r) != 1 || math.Abs(r[0].Verdict-(2/(1+.5*(want+1)/2)-1)) > 1e-11 || len(r[0].Trace) != 3 {
		t.Fatalf("%+v %v", r, err)
	}
}
