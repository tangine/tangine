//ff:func feature=engine type=engine control=sequence
//ff:what Run — rejects run cycles then recursively evaluates and fires each node's handler
package tangine

import "fmt"

// Run pre-evaluates the whole graph (full pass) then fires each Active node's run handler and,
// for Active nodes with a declared sub-graph, Runs that sub-graph (execution composition).
// At the top-level entry it rejects static run cycles once via detectRunCycle, then resolves
// options, forces Trace and Duration off so the
// full pass runs on shared non-reset state, and delegates the recursive dispatch to runDepth.
// It returns the active claim result plus the whole graph's Trace (every node, registration order).
func (g *Graph) Run(ctx Context, opts ...EvalOption) ([]EvalResult, Trace, error) {
	if g == nil {
		return nil, Trace{}, fmt.Errorf("tangine: nil graph")
	}
	if ctx == nil {
		return nil, Trace{}, fmt.Errorf("tangine: ctx must not be nil")
	}
	opt, err := resolveOption(opts)
	if err != nil {
		return nil, Trace{}, err
	}
	if err := GoContext(ctx).Err(); err != nil {
		return nil, Trace{}, err
	}
	if err := detectRunCycle(g, opt.Method); err != nil {
		return nil, Trace{}, err
	}
	opt.Trace = false
	opt.Duration = false
	return g.runDepth(ctx, opt, 0)
}
