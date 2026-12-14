//ff:type feature=engine type=model
//ff:what memoEntry — one memoized rule call: its backing, result, measured duration, and completion signal
package toulmin

import "time"

// memoEntry is one rule call recorded in a ruleMemo. The goroutine that
// claimed it fills verdict, evidence, dur and err, then closes done; others
// wait on done and read the same result. failed (guarded by ruleMemo.mu)
// marks a call that ended in an error so later claims call the rule again.
type memoEntry struct {
	backing  Backing
	done     chan struct{}
	verdict  float64
	evidence any
	dur      time.Duration
	err      error
	failed   bool
}
