//ff:func feature=engine type=engine control=sequence
//ff:what evaluateRows — publish one claim and its detail record after successful evaluation
package tangine

import "fmt"

func (g *Graph) evaluateRows(ctx Context, opts ...EvalOption) (float64, []EvalResult, error) {
	if g == nil {
		return 0, nil, fmt.Errorf("tangine: nil graph")
	}
	if ctx == nil {
		return 0, nil, fmt.Errorf("tangine: ctx must not be nil")
	}
	opt, err := resolveOption(opts)
	if err != nil {
		return 0, nil, err
	}
	results, ec, err := g.evaluate(ctx, opt, false)

	if ec != nil && !opt.Trace {
		ec.home.release(ec)
	}
	if err != nil {
		return 0, nil, err
	}
	verdict := results[0].Verdict
	publishJudgment(ctx, g.name, verdict, results)
	return verdict, results, nil
}
