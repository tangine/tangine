//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what Tick — evaluate independent claims followed by mandatory stop claims
package toulmin

import (
	"fmt"
	"maps"
	"slices"
)

// Tick advances one round. Each graph reads the previous judgments. Stop
// graphs see the new claims together and the previous stop judgments.
// Missing participants start at zero with no evidence. Options are keyed
// by graph name. The caller decides how to combine the returned stop claims.
// Use one writer per context. Rule inputs and evidence must be immutable.
func Tick(ctx Context, graphs, stops []*Graph, options map[string]EvalOption) (map[string]EvalResult, error) {
	if ctx == nil || len(graphs) == 0 || len(stops) == 0 {
		return nil, fmt.Errorf("toulmin: tick requires context, claims and stop graphs")
	}
	raw, _ := ctx.Get("judgments")
	old, ok := raw.(map[string]any)
	if raw != nil && !ok {
		return nil, fmt.Errorf("toulmin: invalid tick judgments")
	}
	snapshot := map[string]any{}
	maps.Copy(snapshot, old)
	seen := map[string]bool{}
	for _, g := range slices.Concat(graphs, stops) {
		if g == nil || g.name == "" || seen[g.name] {
			return nil, fmt.Errorf("toulmin: tick requires distinct named graphs")
		}
		seen[g.name] = true
		if _, ok := snapshot[g.name]; !ok {
			snapshot[g.name] = judgmentRecord(0, nil)
		}
	}
	for name := range options {
		if !seen[name] {
			return nil, fmt.Errorf("toulmin: unknown tick graph %q", name)
		}
	}
	pending := map[string]any{}
	_, err := tickPhase(ctx, graphs, options, snapshot, pending)
	if err != nil {
		return nil, err
	}
	maps.Copy(snapshot, pending)
	result, err := tickPhase(ctx, stops, options, snapshot, pending)
	if err != nil {
		return nil, err
	}
	if c, ok := ctx.(interface{ storeTick(map[string]any) }); ok {
		c.storeTick(pending)
	} else {
		maps.Copy(snapshot, pending)
		ctx.Set("judgments", snapshot)
	}
	return result, nil
}
