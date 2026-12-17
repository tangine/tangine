//ff:func feature=engine type=engine control=sequence
//ff:what planFor — reuse the DAG plan or compile the opt-in recurrent plan once
package toulmin

func (g *Graph) planFor(method EvalMethod) *evalPlan {
	p := g.plan()
	if method != Recursive || p.err == nil || p.static != nil {
		return p
	}
	p.recurrentOnce.Do(func() {
		s, err := newEvalContext(g.rules, g.defeats, g.supersedes, g.roles, Recursive)
		q := &evalPlan{static: s, err: err}
		if err == nil {
			q.claim, q.err = g.validateClaim(s.attackerSet)
		}
		p.recurrent = q
	})
	return p.recurrent
}
