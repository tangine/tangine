//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what equilibrium — shunting equilibrium and relaxation rate for fixed inputs
package toulmin

import "math"

func (ec *evalContext) equilibrium(id string, eval func(string) float64) (float64, float64) {
	alpha := ec.alpha
	if alpha == 0 {
		alpha = 1
	}
	base := ec.ruleVerdict[id]
	if ec.strMap[id] == Strict {
		return ec.settle(id, (1+base)/2, base, 1), alpha
	}
	s, a, gate := 0., 0., 1.
	kinds := ec.supports[id]
	for i, source := range ec.edges[id] {
		force := ec.edgeForce(id, i)
		score := math.Max(0, eval(source))
		support := i < len(kinds) && kinds[i]
		if !support && ec.isExceptAttacker(source) {
			gate *= max(0., 1 - force*score)
			continue
		}
		if ec.exponent != 0 && ec.exponent != 1 {
			score = math.Pow(score, ec.exponent)
		}
		if support {
			s += force * score
		} else {
			a += force * score
		}
	}
	if base == -1 && ec.hasSupport[id] {
		ec.active[id] = s > 0
	}
	rate := alpha + s + a
	// Normalize before multiplying to keep very small Alpha usable.
	v := (alpha/rate)*base + (s-a)/rate
	applicability := ((alpha/(alpha+s))*((1+base)/2) + s/(alpha+s)) * gate
	return ec.settle(id, applicability, v, gate), rate
}
