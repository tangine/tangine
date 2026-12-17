//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what graphVerdict — classify a single DAG conclusion, leave cyclic evaluation unchanged
package toulmin

func graphVerdict(results []EvalResult, cyclic bool) float64 {
	if !cyclic {
		if len(results) == 0 {
			return -1
		}
		return results[0].Verdict
	}
	verdict := -1.0
	for _, r := range results {
		if r.Verdict > verdict {
			verdict = r.Verdict
		}
	}
	return verdict
}
