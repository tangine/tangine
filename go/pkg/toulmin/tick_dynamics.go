package toulmin

import (
	"fmt"
	"maps"
	"slices"
)

// Weaken sets tick rates on the most recently wired edge from r to target.
// Rates are fractions in [0,1]. Graphs remain immutable during evaluation.
func (r *Rule) Weaken(target *Rule, decay, recovery float64, floor ...float64) {
	r.tickRates(target, decay, recovery, false, floor)
}

// Strengthen increases current force on activation, capped at two by default.
func (r *Rule) Strengthen(target *Rule, growth, recovery float64, ceiling ...float64) {
	r.tickRates(target, growth, recovery, true, ceiling)
}

func (r *Rule) tickRates(target *Rule, decay, recovery float64, grow bool, limit []float64) {
	if r == nil || r.graph == nil {
		return
	}
	g := r.graph
	if target == nil || target.graph != g || !(decay >= 0 && decay <= 1 && recovery >= 0 && recovery <= 1) {
		g.wiringErr = fmt.Errorf("toulmin: invalid tick edge or rates outside [0,1]")
		g.touch()
		return
	}
	for i := len(g.defeats) - 1; i >= 0; i-- {
		d := &g.defeats[i]
		if d.fromIndex == r.idx && d.toIndex == target.idx {
			if d.ratesSet {
				g.wiringErr = fmt.Errorf("toulmin: duplicate tick rates")
				g.touch()
				return
			}
			d.floor, d.ceiling = 0, 2
			if len(limit) == 1 {
				if grow {
					d.ceiling = limit[0]
				} else {
					d.floor = limit[0]
				}
			}
			if len(limit) > 1 || !(d.floor >= 0 && d.floor <= d.force && d.ceiling >= d.force && d.ceiling <= 2) {
				g.wiringErr = fmt.Errorf("toulmin: edge bounds must contain the base force and lie in [0,2]")
				g.touch()
				return
			}
			d.ratesSet = true
			if grow {
				decay = -decay
			}
			d.decay, d.recovery = decay, recovery
			g.adaptive = true
			g.touch()
			return
		}
	}
	g.wiringErr = fmt.Errorf("toulmin: wire edge before setting tick rates")
	g.touch()
}

type TickTrace struct {
	Previous, Raw, Retained float64
	Edges                   []TickEdgeTrace
}
type TickEdgeTrace struct {
	Source, Target                  string
	Base, Current, Activation, Next float64
}

// Copy only mutable rows. No state is written to the shared evaluation plan.
func (g *Graph) tickForces(ec *evalContext, prior map[string]any) []float64 {
	rows, _ := prior["results"].([]EvalResult)
	var prev []float64
	if len(rows) == 1 && len(rows[0].nextForces) == len(g.defeats) {
		prev = rows[0].nextForces
	}
	current := make([]float64, len(g.defeats))
	ec.forces = maps.Clone(ec.forces)
	positions := map[string]int{}
	for i, d := range g.defeats {
		pos := positions[d.to]
		positions[d.to]++
		if pos == 0 {
			ec.forces[d.to] = slices.Clone(ec.forces[d.to])
		}
		f := d.force
		if prev != nil && (d.decay != 0 || d.recovery != 0) {
			f = prev[i]
		}
		current[i] = f
		ec.forces[d.to][pos] = f
	}
	return current
}
func (g *Graph) finishTick(ec *evalContext, prior map[string]any, opt EvalOption, current []float64, result *EvalResult) {
	previous, _ := prior["verdict"].(float64)
	raw := result.Verdict
	result.Verdict = opt.Retention*previous + (1-opt.Retention)*raw
	if opt.Trace {
		result.TickTrace = &TickTrace{Previous: previous, Raw: raw, Retained: result.Verdict}
	}
	for i, f := range current {
		d := g.defeats[i]
		if d.decay == 0 && d.recovery == 0 {
			continue
		}
		activation := max(0., ec.verdictCache[d.from])
		next := max(d.floor, min(d.ceiling, f*(1-d.decay*activation)+d.recovery*(d.force-f)))
		current[i] = next
		if opt.Trace {
			t := result.TickTrace
			t.Edges = append(t.Edges, TickEdgeTrace{d.from, d.to, d.force, f, activation, next})
		}
	}
	result.nextForces = current
}
