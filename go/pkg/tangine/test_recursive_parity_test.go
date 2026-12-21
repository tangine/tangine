//ff:func feature=engine type=engine control=sequence
//ff:what TestRecursiveParity — asymmetric cycle with a silent exception
package tangine

import (
	"math"
	"testing"
)

func TestRecursiveParity(t *testing.T) {
	g := NewGraph("parity")
	a := g.Rule(WarrantA)
	b := g.Rule(func(Context, Backing) (float64, any) { return .4, nil })
	e := g.Except(func(Context, Backing) (float64, any) { return 0, nil })
	a.Attacks(b, .7)
	b.Attacks(a, .3)
	e.Attacks(a, .25)
	a.Attacks(g.Rule(RebuttalB))
	opt := EvalOption{Method: Recursive, Alpha: 1.5, N: 2}
	rows, tr, err := g.Run(NewContext(), opt)
	if err != nil || len(rows) != 1 || len(tr.All()) != 4 {
		t.Fatal(rows, err)
	}
	if math.Abs(tr.All()[0].Verdict-1) > 1e-11 || math.Abs(tr.All()[1].Verdict-(-.1/2.2)) > 1e-11 {
		t.Fatal(tr.All())
	}
	_, ec, err := g.evaluate(NewContext(), opt, false)
	if err != nil || ec.applicability[a.id] != 1 || ec.applicability[b.id] != .7 {
		t.Fatal(err)
	}
}
