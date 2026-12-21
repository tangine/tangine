//ff:func feature=engine type=engine control=sequence
//ff:what calc — shunting lazy recursive verdict computation
package tangine

// calc computes the verdict for a node using lazy shunting.
// Executes func on first visit (through the Context's rule memo, see
// callRule), caches result. Returns [-1.0, +1.0].
// A node whose rule verdict is -1 (not applicable) returns -1 without
// evaluating its attackers unless it can receive support.
// Sets ec.err and returns -1.0 if a rule function panics or returns an
// out-of-range verdict.
// Cyclic components are solved before descending into their dependencies.
func (ec *evalContext) calc(id string, ctx Context) float64 {
	if ec.err != nil {
		return -1.0
	}
	if v, ok := ec.verdictCache[id]; ok {
		return v
	}
	if c := ec.cycles[id]; c != nil {
		return ec.solveCycle(c, id, ctx, EvalOption{})
	}
	if err := ec.bindRule(id, ctx, EvalOption{}); err != nil {
		ec.err = err
		return -1
	}
	if !ec.active[id] && (!ec.hasSupport[id] || ec.strMap[id] == Strict) {
		return -1.0
	}
	return ec.combine(id, func(aid string) float64 { return ec.calc(aid, ctx) })
}
