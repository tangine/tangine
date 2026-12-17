//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what checkMemoParity — Evaluate (plain and Trace) and Run agree between a memo Context and a plain one
package toulmin

import (
	"reflect"
	"testing"
)

// checkMemoParity fails t unless g gives the same results and traces with
// memo and plain (Run traces compared apart from Ground, the ctx itself).
func checkMemoParity(t *testing.T, g *Graph, memo, plain Context) {
	t.Helper()
	for _, opt := range []EvalOption{{}, {Trace: true}} {
		_, got, err := g.evaluateRows(memo, opt)
		_, want, werr := g.evaluateRows(plain, opt)
		if err != nil || werr != nil || !reflect.DeepEqual(got, want) {
			t.Fatalf("trace=%v: memo %#v (%v) != plain %#v (%v)", opt.Trace, got, err, want, werr)
		}
	}
	gr, gt, err := g.Run(memo)
	wr, wt, werr := g.Run(plain)
	ga, wa := gt.All(), wt.All()
	for i := range ga {
		ga[i].Ground, wa[i].Ground = nil, nil
	}
	if err != nil || werr != nil || !reflect.DeepEqual(gr, wr) || !reflect.DeepEqual(ga, wa) {
		t.Fatalf("Run differs: %#v vs %#v", ga, wa)
	}
}
