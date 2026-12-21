//ff:func feature=engine type=engine control=sequence
//ff:what calcTrace — shunting lazy recursive verdict computation with trace
package tangine

// calcTrace computes the verdict like calc, but also collects TraceEntry
// for each executed rule. Role is resolved from roleMap or inferred.
// When duration is true, measures execution time per rule.
// Returns -1.0 immediately if ec.err is set.
// Cyclic components are solved before descending into their dependencies.
func (ec *evalContext) calcTrace(id string, ctx Context, duration bool) float64 {
	if ec.err != nil {
		return -1.0
	}
	if v, ok := ec.verdictCache[id]; ok {
		return v
	}
	if c := ec.cycles[id]; c != nil {
		return ec.solveCycle(c, id, ctx, EvalOption{Trace: true, Duration: duration})
	}
	if err := ec.bindRule(id, ctx, EvalOption{Trace: true, Duration: duration}); err != nil {
		ec.err = err
		return -1
	}
	if !ec.active[id] && (!ec.hasSupport[id] || ec.strMap[id] == Strict) {
		return -1.0
	}
	return ec.combine(id, func(aid string) float64 { return ec.calcTrace(aid, ctx, duration) })
}
