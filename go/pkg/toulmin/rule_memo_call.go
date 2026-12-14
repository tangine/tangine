//ff:func feature=engine type=engine control=sequence
//ff:what call — runs a rule once per key, value-equal backing, and Context generation; others reuse or wait
package toulmin

import "time"

// call returns the memoized result of fn(ctx, backing) for key, running fn
// (through timedCall) only when no call with value-equal resolved backing
// (the backing' inputs as fn will read them now) is recorded. A
// concurrent caller of the same call waits for the first one instead of
// running fn again. The recorded duration is the one measured when fn ran.
func (m *ruleMemo) call(key uintptr, fn func(Context, Backing) (float64, any), ctx Context, backing, resolved Backing) (float64, any, time.Duration, error) {
	e, owner := m.claim(key, resolved)
	if !owner {
		<-e.done
		return e.verdict, e.evidence, e.dur, e.err
	}
	v, evidence, dur, err := timedCall(fn, ctx, backing)
	m.settle(e, v, evidence, dur, err)
	return v, evidence, dur, err
}
