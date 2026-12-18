//ff:func feature=engine type=engine control=selection
//ff:what evaluate — shared graph evaluation for Evaluate (lazy) and Run (full)
package toulmin

// evaluate traverses the defeats graph and returns the claim result with the evalContext.
// When full is true, every node is calc'd so inactive nodes also have their state filled.
// Unsupported cycles, failed convergence and rule panics return errors.
func (g *Graph) evaluate(ctx Context, opt EvalOption, full bool) ([]EvalResult, *evalContext, error) {
	p := g.planFor(opt.Method)
	ec, err := p.context()
	if err != nil {
		return nil, nil, err
	}
	ec.alpha, ec.exponent = opt.Alpha, opt.N
	tick, _ := ctx.(*tickContext)
	var current []float64
	if tick != nil && tick.graph == g && g.adaptive {
		original := ec.forces
		defer func() { ec.forces = original }()
		current = g.tickForces(ec, tick.prior)
	}
	var results []EvalResult
	r := g.rules[p.claim]
	verdict := ec.evalRule(r.Name, ctx, opt)
	if ec.err != nil {
		return nil, nil, ec.err
	}
	if !full || ec.active[r.Name] {
		result := EvalResult{Name: shortName(r.Name), Verdict: verdict, Evidence: ec.evidence[r.Name], Applicability: ec.applicability[r.Name]}
		if opt.Trace {
			result.Trace = ec.tracedExclusions(ctx)
		}
		if ec.err != nil {
			return nil, nil, ec.err
		}
		if tick != nil && tick.graph == g && (g.adaptive || opt.Retention != 0) {
			g.finishTick(ec, tick.prior, opt, current, &result)
		}
		results = append(results, result)
	}
	if full {
		ec.fillAll(g.rules, ctx)
		if ec.err != nil {
			return nil, ec, ec.err
		}
	}
	return results, ec, nil
}
