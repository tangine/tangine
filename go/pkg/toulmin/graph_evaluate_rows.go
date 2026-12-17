//ff:func feature=engine type=engine control=sequence
//ff:what evaluateRows — evaluate and publish the detailed record before releasing pooled state
package toulmin

import "fmt"

func (g *Graph) evaluateRows(ctx Context, opts ...EvalOption) (float64, []EvalResult, error) {
	if ctx == nil {
		return 0, nil, fmt.Errorf("toulmin: ctx must not be nil")
	}
	opt, err := resolveOption(opts)
	if err != nil {
		return 0, nil, err
	}
	results, ec, err := g.evaluate(ctx, opt, false)
	cyclic := ec != nil && len(ec.cycles) != 0
	if ec != nil && !opt.Trace {
		ec.home.release(ec)
	}
	if err != nil {
		return 0, nil, err
	}
	verdict := graphVerdict(results, cyclic)
	publishJudgment(ctx, g.name, verdict, results)
	return verdict, results, nil
}
