//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what tickPhase — evaluate against a common snapshot without publishing to the parent
package toulmin

import "fmt"

func tickPhase(ctx Context, graphs []*Graph, options map[string]EvalOption, snapshot, pending map[string]any) (map[string]EvalResult, error) {
	results := make(map[string]EvalResult, len(graphs))
	for _, g := range graphs {
		prior, _ := snapshot[g.name].(map[string]any)
		local := &tickContext{graph: g, prior: prior, Context: GoContext(ctx), ground: ctx, local: map[string]any{"judgments": snapshot}}
		v, rows, err := g.evaluateRows(local, options[g.name])
		if err != nil {
			return nil, fmt.Errorf("toulmin: tick %q: %w", g.name, err)
		}
		pending[g.name] = judgmentRecord(v, rows)
		results[g.name] = rows[0]
	}
	return results, nil
}
