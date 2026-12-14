//ff:func feature=engine type=engine control=sequence
//ff:what publishJudgment — preserve memoized rules when recording a successful evaluation
package toulmin

import "maps"

func publishJudgment(ctx Context, name string, results []EvalResult) {
	if c, ok := ctx.(interface{ storeJudgment(string, []EvalResult) }); ok {
		c.storeJudgment(name, results)
		return
	}
	raw, _ := ctx.Get("judgments")
	old, _ := raw.(map[string]any)
	records := map[string]any{}
	maps.Copy(records, old)
	records[name] = judgmentRecord(results)
	ctx.Set("judgments", records)
}
