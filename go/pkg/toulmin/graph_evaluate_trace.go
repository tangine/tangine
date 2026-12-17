//ff:func feature=engine type=engine control=sequence
//ff:what EvaluateTrace — return the same claim and evidence plus this invocation's trace
package toulmin

// EvaluateTrace enables tracing without changing the caller's options.
// The trace belongs to this evaluation, independent of later judgments.
func (g *Graph) EvaluateTrace(ctx Context, opts ...EvalOption) (float64, any, []TraceEntry, error) {
	opt, err := resolveOption(opts)
	if err != nil {
		return 0, nil, nil, err
	}
	opt.Trace = true
	v, rows, err := g.evaluateRows(ctx, opt)
	if err != nil || len(rows) == 0 {
		return v, nil, nil, err
	}
	if len(rows) > 1 {
		return v, rows, rows[0].Trace, nil
	}
	return v, rows[0].Evidence, rows[0].Trace, nil
}
