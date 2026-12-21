//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestSupports — support and shunting regression
package tangine

import (
	"math"
	"testing"
)

func TestSupports(t *testing.T) {
	for _, tc := range []struct{ base, s, a, alpha, n, want float64 }{
		{-1, 1, 0, 1, 1, 0}, {-.5, 1, 0, 1, 1, .25}, {0, 1, 1, 1, 1, 0},
		{.5, 0, -.1, 1, 1, .5}, {.5, -.3, 0, 1, .5, .5}, {0, .5, 1, 2, 2, -.75 / 3.25},
		{0, 1, 0, math.SmallestNonzeroFloat64, 1, 1},
	} {
		g := NewGraph("support")
		r := g.Rule(func(Context, Backing) (float64, any) { return tc.base, "claim" })
		s := g.Rule(func(Context, Backing) (float64, any) { return tc.s, "pro" })
		a := g.Counter(func(Context, Backing) (float64, any) { return tc.a, "con" })
		a.Attacks(r)
		s.Supports(r)
		for _, m := range []EvalMethod{Matrix, Recursive} {
			opt := EvalOption{Method: m, Alpha: tc.alpha, N: tc.n}
			v, e, tr, err := g.EvaluateTrace(NewContext(), opt)
			if err != nil || e != "claim" || len(tr) != 3 || math.Abs(v-tc.want) > 1e-12 {
				t.Fatal(tc, v, e, tr, err)
			}
			rows, _, err := g.Run(NewContext(), opt)
			if err != nil || len(rows) != 1 || rows[0].Verdict != v {
				t.Fatal(tc, rows, err)
			}
		}
	}
}
