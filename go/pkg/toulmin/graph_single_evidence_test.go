//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestSingleEvidence — both public entry points return the same claim evidence and continuous score
package toulmin

import (
	"math"
	"testing"
)

func TestSingleEvidence(t *testing.T) {
	for _, value := range []float64{-1, -0.25, 0, 0.75, 1} {
		ctx := NewContext()
		g := NewGraph("single")
		ev := &Fact{Actual: value}
		root := g.Rule(func(Context, Backing) (float64, any) { return value, ev })
		g.Counter(func(Context, Backing) (float64, any) { return 1, "counter" }).Attacks(root, 0.5)
		v, e, err := g.Evaluate(ctx)
		vt, et, tr, te := g.EvaluateTrace(ctx)
		if err != nil || te != nil || e != ev || et != ev || len(tr) == 0 || tr[0].Verdict != v || vt != v || math.Abs(v-((value+1)/1.5-1)) > 1e-12 {
			t.Fatalf("input %v: %v %v %v %v %v %v", value, v, e, err, vt, et, te)
		}
	}
}
