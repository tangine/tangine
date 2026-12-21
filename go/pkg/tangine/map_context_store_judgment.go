//ff:func feature=engine type=engine control=sequence
//ff:what storeJudgment — publish an independent snapshot without changing input generation
package tangine

func (c *MapContext) storeJudgment(name string, verdict float64, results []EvalResult) {
	c.judgmentMu.RLock()
	defer c.judgmentMu.RUnlock()
	c.judgments.Store(name, judgmentRecord(verdict, results))
}
