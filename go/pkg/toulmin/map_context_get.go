//ff:func feature=engine type=model control=sequence
//ff:what Get — retrieves a value from MapContext by key
package toulmin

// Get returns the value for key and whether it was found.
func (c *MapContext) Get(key string) (any, bool) {
	if key == "judgments" {
		c.judgmentMu.RLock()
		defer c.judgmentMu.RUnlock()
		values := map[string]any{}
		c.judgments.Range(func(k, v any) bool {
			record := v.(map[string]any)
			values[k.(string)] = judgmentRecord(record["verdict"].(float64), record["results"].([]EvalResult))
			return true
		})
		if len(values) == 0 {
			return nil, false
		}
		return values, true
	}
	v, ok := c.data[key]
	return v, ok
}
