//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestSupportsValidation — support and shunting regression
package tangine

import (
	"math"
	"testing"
)

func TestSupportsValidation(t *testing.T) {
	for _, f := range [][]float64{{-1}, {2}, {math.NaN()}, {1, 1}, nil} {
		g := NewGraph("invalid")
		a, b := g.Rule(WarrantA), g.Rule(RebuttalB)
		a.Supports(b, f...)
		if f == nil {
			a.Supports(b)
		}
		if _, _, err := g.Evaluate(NewContext()); err == nil {
			t.Fatal(f)
		}
	}
	silent := NewGraph("silent")
	target := silent.Rule(func(Context, Backing) (float64, any) { return -1, "inactive" })
	silent.Rule(func(Context, Backing) (float64, any) { return 0, "silent" }).Supports(target)
	rows, _, err := silent.Run(NewContext())
	if err != nil || len(rows) != 0 {
		t.Fatal(rows, err)
	}
	g := NewGraph("gate")
	r := g.Rule(func(Context, Backing) (float64, any) { return -.5, nil })
	g.Rule(WarrantA).Supports(r)
	g.Except(RebuttalB).Attacks(r)
	if v, _, err := g.Evaluate(NewContext()); err != nil || v != -1 {
		t.Fatal(v, err)
	}
}
