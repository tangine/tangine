//ff:func feature=engine type=engine control=sequence
//ff:what settle — records a claimed call's result, marks failures, and wakes its waiters
package tangine

import "time"

// settle stores the result of the call e was claimed for and closes done.
// A failed call (err != nil) is marked so the next claim runs the rule again.
func (m *ruleMemo) settle(e *memoEntry, verdict float64, evidence any, dur time.Duration, err error) {
	e.verdict, e.evidence, e.dur, e.err = verdict, evidence, dur, err
	if err != nil {
		m.mu.Lock()
		e.failed = true
		m.mu.Unlock()
	}
	close(e.done)
}
