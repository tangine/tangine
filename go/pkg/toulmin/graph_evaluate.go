//ff:func feature=engine type=engine control=sequence
//ff:what Evaluate — return the single claim verdict and its own evidence
package toulmin

// Evaluate evaluates one claim. An invalid DAG returns an error before
// calling any rule. Trace and Duration keep details in the judgment record.
func (g *Graph) Evaluate(ctx Context, opts ...EvalOption) (float64, any, error) {
	v, rows, err := g.evaluateRows(ctx, opts...)
	if err != nil || len(rows) == 0 {
		return v, nil, err
	}
	// Only the deferred recursive solver can return multiple rows.
	if len(rows) > 1 {
		return v, rows, nil
	}
	return v, rows[0].Evidence, nil
}
