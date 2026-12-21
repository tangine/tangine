//ff:func feature=engine type=engine control=sequence
//ff:what publishJudgment — preserve memoized rules when recording a successful evaluation
package tangine

import "maps"

func publishJudgment(ctx Context, name string, verdict float64, results []EvalResult) {
	if c, ok := ctx.(interface {
		storeJudgment(string, float64, []EvalResult)
	}); ok {
		c.storeJudgment(name, verdict, results)
		return
	}
	raw, _ := ctx.Get("judgments")
	old, _ := raw.(map[string]any)
	records := map[string]any{}
	maps.Copy(records, old)
	records[name] = judgmentRecord(verdict, results)
	ctx.Set("judgments", records)
}
