//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what evaluate — shared graph evaluation for Evaluate (lazy) and Run (full)
package toulmin

// evaluate traverses the defeats graph and returns warrant results with the evalContext.
// When full is true, every node is calc'd so inactive nodes also have their state filled.
// Unsupported cycles, failed convergence and rule panics return errors.
func (g *Graph) evaluate(ctx Context, opt EvalOption, full bool) ([]EvalResult, *evalContext, error) {
	p := g.plan()
	if opt.Method == Recursive && p.err != nil && p.static == nil {
		p.recurrentOnce.Do(func() {
			s, err := newEvalContext(g.rules, g.defeats, g.supersedes, g.roles, Recursive)
			p.recurrent = &evalPlan{static: s, err: err}
		})
		p = p.recurrent
	}
	ec, err := p.context()
	if err != nil {
		return nil, nil, err
	}
	ec.alpha, ec.exponent = opt.Alpha, opt.N
	var results []EvalResult
	candidates := g.rules
	if len(ec.cycles) == 0 {
		candidates = g.rules[p.claim : p.claim+1]
	}
	for _, r := range candidates {
		if len(ec.cycles) > 0 && !isWarrant(ec.attackerSet, r.Strength, r.Name) {
			continue
		}
		if opt.Trace {
			ec.reset()
		}
		verdict := ec.evalRule(r.Name, ctx, opt)
		if ec.err != nil {
			return nil, nil, ec.err
		}
		if !ec.active[r.Name] && (full || len(ec.cycles) > 0) {
			continue
		}
		result := EvalResult{Name: shortName(r.Name), Verdict: verdict, Evidence: ec.evidence[r.Name], Applicability: ec.applicability[r.Name]}
		if opt.Trace {
			result.Trace = ec.tracedExclusions(ctx)
		}
		if ec.err != nil {
			return nil, nil, ec.err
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
