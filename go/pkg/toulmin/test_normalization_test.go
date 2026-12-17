//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestNormalization — Alpha and N affect only rebuttals, including cyclic self-attack
package toulmin

import (
	"math"
	"testing"
)

func TestNormalization(t *testing.T) {
	g := NewGraph("options")
	a := g.Rule(WarrantA)
	g.Counter(func(Context, Backing) (float64, any) { return 0, nil }).Attacks(a, .5)
	g.Except(RebuttalB).Attacks(a, .25)
	for _, opt := range []EvalOption{{Alpha: 2, N: 2}, {Alpha: 2, N: 2, Method: Recursive}, {}, {Alpha: 1, N: 1}} {
		_, r, err := g.evaluateRows(NewContext(), opt)
		want := 1.5/1.25 - 1
		if opt.N == 2 {
			want = 1.5/1.0625 - 1
		}
		if err != nil || len(r) != 1 || math.Abs(r[0].Verdict-want) > 1e-12 {
			t.Fatalf("%v: %v %v", opt, r, err)
		}
	}
	for _, v := range []float64{-1, math.NaN(), math.Inf(1)} {
		if _, _, err := g.Evaluate(NewContext(), EvalOption{Alpha: v}); err == nil {
			t.Fatal(v)
		}
		if _, _, err := g.Evaluate(NewContext(), EvalOption{N: v}); err == nil {
			t.Fatal(v)
		}
	}
	g = NewGraph("self")
	a = g.Rule(WarrantA)
	a.Attacks(a)
	a.Attacks(g.Rule(RebuttalB))
	_, _, r, err := g.EvaluateTrace(NewContext(), EvalOption{Method: Recursive, Alpha: 2, N: 2})
	if err != nil || len(r) != 2 {
		t.Fatal(r, err)
	}
	x := (1 + r[1].Verdict) / 2
	if math.Abs(x-1/(1+x*x/2)) > 1e-11 {
		t.Fatal(x)
	}
}
