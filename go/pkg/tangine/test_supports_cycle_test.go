//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestSupportsCycle — support and shunting regression
package tangine

import (
	"math"
	"testing"
)

func TestSupportsCycle(t *testing.T) {
	for _, mixed := range []bool{false, true} {
		g := NewGraph("feedback")
		calls := 0
		a := g.Rule(func(Context, Backing) (float64, any) { calls++; return .5, "a" })
		b := g.Rule(func(Context, Backing) (float64, any) { calls++; return .4, "b" })
		c := g.Rule(func(Context, Backing) (float64, any) { calls++; return 0, "claim" })
		a.Supports(b, .5)
		b.Supports(c)
		if _, _, err := g.Evaluate(NewContext()); err != nil {
			t.Fatal(err)
		}
		calls = 0
		if mixed {
			b.Attacks(a, .25)
		} else {
			b.Supports(a, .25)
		}
		if _, _, err := g.Evaluate(NewContext()); err == nil || calls != 0 {
			t.Fatal(err, calls)
		}
		v, _, trace, err := g.EvaluateTrace(NewContext(), EvalOption{Method: Recursive})
		if err != nil || calls != 3 || len(trace) != 3 {
			t.Fatal(trace, calls, err)
		}
		vals := map[any]float64{}
		for _, entry := range trace {
			vals[entry.Evidence] = entry.Verdict
		}
		x, y := vals["a"], vals["b"]
		sign := 1.
		if mixed {
			sign = -1
		}
		if math.Abs(x*(1+.25*y)-(.5+sign*.25*y)) > 1e-11 || math.Abs(y*(1+.5*x)-(.4+.5*x)) > 1e-11 || math.Abs(v-y/(1+y)) > 1e-11 {
			t.Fatal(trace)
		}
	}
}
