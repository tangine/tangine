//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestRuleMemoCall — runs once for concurrent value-equal calls; waiters get the same result and duration
package toulmin

import (
	"sync"
	"testing"
	"time"
)

func TestRuleMemoCall(t *testing.T) {
	m := newRuleMemo()
	ctx := NewContext()
	release := make(chan struct{})
	runs := 0
	fn := func(Context, Backing) (float64, any) {
		runs++
		<-release
		return 0.25, "ev"
	}
	type result struct {
		v   float64
		ev  any
		dur time.Duration
		err error
	}
	results := make([]result, 8)
	var wg sync.WaitGroup
	for i := range results {
		wg.Add(1)
		go func(i int) {
			defer wg.Done()
			v, ev, dur, err := m.call(9, fn, ctx, nil, Backing{InSpec{Name: "a", Value: "b"}})
			results[i] = result{v, ev, dur, err}
		}(i)
	}
	time.Sleep(20 * time.Millisecond)
	close(release)
	wg.Wait()
	for _, r := range results {
		if r != results[0] || r.v != 0.25 || r.ev != "ev" || r.err != nil {
			t.Fatalf("results differ: %#v", results)
		}
	}
	if runs != 1 {
		t.Fatalf("fn ran %d times", runs)
	}
}
