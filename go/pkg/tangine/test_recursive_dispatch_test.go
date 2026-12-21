//ff:func feature=engine type=engine control=sequence
//ff:what TestRecursiveDispatch — solve before dispatch, evaluate external gates just once
package tangine

import (
	"math"
	"testing"
)

func TestRecursiveDispatch(t *testing.T) {
	calls, fired := 0, 0
	g := NewGraph("dispatch")
	a := g.Rule(func(Context, Backing) (float64, any) { calls++; return 1, nil })
	a.RunOn(func(TraceEntry, Trace) error { fired++; return nil })
	a.Attacks(a)
	a.Attacks(g.Rule(WarrantA))
	_, _, err := g.Run(NewContext(), EvalOption{Method: Recursive, N: 100})
	if err == nil || calls != 1 || fired != 0 {
		t.Fatal(err, calls, fired)
	}
	g.Except(RebuttalB).Attacks(a, .1)
	r, _, err := g.Run(NewContext(), EvalOption{Method: Recursive})
	if err != nil || calls != 2 || fired != 1 || len(r) != 1 {
		t.Fatal(err, calls, fired, r)
	}
	h := 2/(r[0].Verdict+1) - 1
	if math.Abs(h-(.8-h)/(1+h)) > 1e-11 {
		t.Fatal(h)
	}
}
