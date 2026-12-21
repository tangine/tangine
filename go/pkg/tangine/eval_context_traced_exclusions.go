//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what tracedExclusions — patch this warrant's own trace with supersede exclusions, return it
package tangine

// tracedExclusions runs the reporting-only resolveSupersedes pass on the current (per-warrant,
// reset) state and marks every trace entry whose full id is superseded by a superseder with a_eff > 0
// as Excluded, then returns the collected trace. resolveSupersedes may set ec.err via ec.calc;
// the caller checks ec.err after this returns, so patching a possibly-errored trace is harmless.
// Keys are full ids, matching ec.trace[i].Name.
func (ec *evalContext) tracedExclusions(ctx Context) []TraceEntry {
	excluded := ec.resolveSupersedes(ctx)
	for i := range ec.trace {
		if v, ok := ec.verdictCache[ec.trace[i].Name]; ok {
			ec.trace[i].Verdict = v
			if ec.hasSupport[ec.trace[i].Name] {
				ec.trace[i].Activated = ec.active[ec.trace[i].Name]
			}
		}
		if excluded[ec.trace[i].Name] {
			ec.trace[i].Excluded = true
		}
	}
	return collectTrace(ec.trace)
}
