//ff:func feature=engine type=engine control=sequence
//ff:what TestRecursiveParity — shared asymmetric cycle fixture for all five ports
package toulmin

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
	_, r, err := g.evaluateRows(NewContext(), EvalOption{Method: Recursive, Alpha: 1.5, N: 2, Trace: true})
	if err != nil || len(r) != 2 {
		t.Fatal(r, err)
	}
	if math.Abs(r[0].Verdict-.6568494870400758) > 1e-11 || math.Abs(r[1].Verdict-.0603911498607137) > 1e-11 {
		t.Fatal(r)
	}
	if r[0].Applicability != .875 || r[1].Applicability != .7 {
		t.Fatal(r)
	}
}
