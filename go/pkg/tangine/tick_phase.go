//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what tickPhase — evaluate against a common snapshot without publishing to the parent
package tangine

import "fmt"

func tickPhase(ctx Context, graphs []*Graph, options map[string]EvalOption, snapshot, pending map[string]any) (map[string]EvalResult, error) {
	results := make(map[string]EvalResult, len(graphs))
	for _, g := range graphs {
		local := &tickContext{GoContext(ctx), ctx, map[string]any{"judgments": snapshot}}
		v, rows, err := g.evaluateRows(local, options[g.name])
		if err != nil {
			return nil, fmt.Errorf("tangine: tick %q: %w", g.name, err)
		}
		pending[g.name] = judgmentRecord(v, rows)
		results[g.name] = rows[0]
	}
	return results, nil
}
