//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestGraphEvaluateMemoConcurrent — concurrent evaluations of one Context run each rule once and agree
package toulmin

import (
	"reflect"
	"sync"
	"testing"
)

func TestGraphEvaluateMemoConcurrent(t *testing.T) {
	ctx := NewContext()
	ctx.Set("w", 0.5)
	ctx.Set("c", 0.25)
	ctx.Set("d", -0.5)
	g := buildMemoGraph()
	memoCalls.Store(0)
	results := make([][]EvalResult, 16)
	errs := make([]error, 16)
	var wg sync.WaitGroup
	for i := range results {
		wg.Add(1)
		go func(i int) {
			defer wg.Done()
			_, results[i], errs[i] = g.evaluateRows(ctx, EvalOption{Trace: i%2 == 0})
		}(i)
	}
	wg.Wait()
	if n := memoCalls.Load(); n != 6 {
		t.Fatalf("want each of the 6 distinct rule calls once, got %d", n)
	}
	for i := range results {
		if errs[i] != nil || !reflect.DeepEqual(results[i], results[i%2]) {
			t.Fatalf("evaluation %d differs: %v (%v) vs %v", i, results[i], errs[i], results[i%2])
		}
	}
}
