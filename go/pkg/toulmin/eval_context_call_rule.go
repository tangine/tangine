//ff:func feature=engine type=engine control=sequence
//ff:what callRule — runs the rule of node id through the Context's memo when it has one and the rule is memoizable
package toulmin

import "time"

// callRule runs node id's rule function with its backing. When ctx carries a
// memo and the function has a memo key, the call goes through the memo, so
// the same function with value-equal resolved backing (resolvedBacking: inputs
// as the rule will read them now) runs once per Context generation
// across warrants, evaluations and graphs; the recorded verdict, evidence and
// duration are returned unchanged on a hit.
func (ec *evalContext) callRule(id string, ctx Context) (float64, any, time.Duration, error) {
	fn, backing := ec.fnMap[id], ec.backingMap[id]
	m, key := memoOf(ctx), ec.memoKeys[id]
	if m == nil || key == 0 {
		return timedCall(fn, ctx, backing)
	}
	return m.call(key, fn, ctx, backing, resolvedBacking(ctx, backing))
}
