//ff:type feature=engine type=model
//ff:what EvalResult — verdict result for a warrant node
package toulmin

// EvalResult holds the verdict and trace for an evaluated warrant.
type EvalResult struct {
	nextForces []float64
	TickTrace  *TickTrace `json:"tickTrace,omitempty"`
	Name       string     `json:"name"`
	Verdict    float64    `json:"verdict"`
	Evidence   any        `json:"evidence,omitempty"`
	// Applicability is the warrant's effective applicability a_eff in [0, 1]:
	// supported applicability multiplied by every exception gate.
	Applicability float64      `json:"applicability"`
	Trace         []TraceEntry `json:"trace"`
}
