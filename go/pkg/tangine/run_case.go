//ff:func feature=engine type=engine control=sequence
//ff:what runCase — evaluates a single test case and asserts expectation
package tangine

import "testing"

// runCase evaluates a single TestCase against the graph and checks the expectation.
func runCase(t *testing.T, g *Graph, tc TestCase) {
	t.Helper()
	ctx := tc.Context
	if ctx == nil {
		ctx = NewContext()
	}
	opt := tc.Option
	opt.Trace = true
	_, results, err := g.evaluateRows(ctx, opt)
	if err != nil {
		t.Fatalf("evaluate error: %v", err)
	}
	if len(results) == 1 && len(results[0].Trace) > 0 && !results[0].Trace[0].Activated {
		results = nil
	}
	if !tc.Option.Trace && !tc.Option.Duration && len(results) == 1 {
		results[0].Trace = nil
	}
	if err := tc.Expect(results); err != nil {
		t.Errorf("%v", err)
	}
}
