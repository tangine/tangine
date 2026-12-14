//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what judgmentRecord — snapshot the highest verdict and the ordered warrant results
package toulmin

import "slices"

func judgmentRecord(results []EvalResult) map[string]any {
	rows := slices.Clone(results)
	verdict := -1.0
	for i, r := range rows {
		if r.Verdict > verdict {
			verdict = r.Verdict
		}
		rows[i].Trace = slices.Clone(r.Trace)
	}
	return map[string]any{"verdict": verdict, "results": rows}
}
