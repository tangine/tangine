//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what solveCycle — synchronous fixed-point iteration over one rebuttal component
package tangine

import (
	"fmt"
	"math"
)

// Only numeric strengths change during iteration. Bind evidence and upstream
// verdicts once. combine writes the next verdict to the per-evaluation cache,
// while internal edges read exclusively from the previous complete round.
func (ec *evalContext) solveCycle(c *rebuttalComponent, id string, ctx Context, opt EvalOption) float64 {
	const tolerance = 1e-12
	const maxRounds = 4096
	prev := make(map[string]float64, len(c.ids))
	for _, v := range c.ids {
		if err := ec.bindRule(v, ctx, opt); err != nil {
			ec.err = err
			return -1
		}
		prev[v] = ec.ruleVerdict[v]
	}
	external := map[string]float64{}
	bindExternal := func(v string) {
		for _, a := range ec.edges[v] {
			if ec.cycles[a] != c {
				external[a] = ec.evalRule(a, ctx, opt)
			}
		}
	}
	for _, v := range c.ids {
		if (ec.active[v] || ec.hasSupport[v]) && ec.strMap[v] != Strict {
			bindExternal(v)
		}
		if ec.err != nil {
			return -1
		}
	}
	read := func(a string) float64 {
		if value, ok := prev[a]; ok {
			return value
		}
		return external[a]
	}
	update := func(v string) float64 {
		if !ec.active[v] && (!ec.hasSupport[v] || ec.strMap[v] == Strict) {
			ec.verdictCache[v] = -1
			return -1
		}
		target, rate := ec.equilibrium(v, read)
		// One synchronous tick with dt/tau=1. Test the equilibrium residual,
		// since small rates alone can produce arbitrarily small steps.
		ec.verdictCache[v] = prev[v] + (-math.Expm1(-rate))*(target-prev[v])
		return target
	}
	parent := GoContext(ctx)
	for round := 0; round < maxRounds; round++ {
		if err := parent.Err(); err != nil {
			ec.err = err
			return -1
		}
		delta := 0.0
		for _, v := range c.ids {
			next := update(v)
			delta = math.Max(delta, math.Abs(next-prev[v]))
		}
		if delta <= tolerance {
			return ec.verdictCache[id]
		}
		for _, v := range c.ids {
			prev[v] = ec.verdictCache[v]
		}
	}
	ec.err = fmt.Errorf("tangine: rebuttal cycle at %q did not converge in %d rounds", id, maxRounds)
	return -1
}
