//ff:func feature=engine type=engine control=sequence
//ff:what storeJudgment — publish an independent snapshot without changing input generation
package toulmin

func (c *MapContext) storeJudgment(name string, results []EvalResult) {
	c.judgments.Store(name, judgmentRecord(results)["results"])
}
