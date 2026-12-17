//ff:type feature=engine type=model
//ff:what EvalOption — evaluation options (method, trace, duration)
package toulmin

// EvalOption controls evaluation behavior.
type EvalOption struct {
	// Method selects the verdict computation algorithm. Default is Matrix.
	Method EvalMethod
	// Alpha scales the denominator offset. Zero selects 1.
	Alpha float64
	// N raises normalized rebuttal scores to this power. Zero selects 1.
	N float64
	// Trace enables per-warrant TraceEntry collection.
	Trace bool
	// Duration enables per-rule execution time measurement in TraceEntry.
	// Automatically enables Trace when true.
	Duration bool
}
