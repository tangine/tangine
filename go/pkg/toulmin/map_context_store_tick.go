//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what storeTick — publish both phases in one snapshot
package toulmin

func (c *MapContext) storeTick(records map[string]any) {
	c.judgmentMu.Lock()
	defer c.judgmentMu.Unlock()
	for name, record := range records {
		c.judgments.Store(name, record)
	}
	c.memo.forget()
}
