//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestRecursiveIsolation — concurrent calls share topology, never evaluation parameters
package tangine

import (
	"math"
	"sync"
	"testing"
)

func TestRecursiveIsolation(t *testing.T) {
	g := NewGraph("isolation")
	a := g.Rule(WarrantA)
	a.Attacks(a)
	a.Attacks(g.Rule(RebuttalB))
	var wg sync.WaitGroup
	check := func(i int) {
		alpha := float64(i%4 + 1)
		opt := EvalOption{Alpha: alpha, Method: Recursive, Trace: i%3 == 0}
		_, r, err := g.evaluateRows(NewContext(), opt)
		if err != nil || len(r) != 1 {
			t.Errorf("%v %v", r, err)
			return
		}
		h := r[0].Verdict
		if math.Abs(h-(alpha-h)/(alpha+h)) > 1e-11 {
			t.Errorf("alpha %g h %g", alpha, h)
		}
		if opt.Trace && math.Abs(r[0].Trace[0].Verdict-r[0].Verdict) > 1e-11 {
			t.Error("missing fixed point in trace")
		}
	}
	for i := range 48 {
		wg.Go(func() { check(i) })
	}
	wg.Wait()
}
