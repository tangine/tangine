//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what judgmentRecord — snapshot the graph verdict and the ordered warrant results
package toulmin

import "slices"

func judgmentRecord(verdict float64, results []EvalResult) map[string]any {
	rows := slices.Clone(results)
	for i := range rows {
		rows[i].Trace = slices.Clone(rows[i].Trace)
	}
	return map[string]any{"verdict": verdict, "results": rows}
}
