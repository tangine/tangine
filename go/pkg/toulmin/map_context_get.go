//ff:func feature=engine type=model control=sequence
//ff:what Get — retrieves a value from MapContext by key
package toulmin

// Get returns the value for key and whether it was found.
func (c *MapContext) Get(key string) (any, bool) {
	if key == "judgments" {
		values := map[string]any{}
		c.judgments.Range(func(k, v any) bool { values[k.(string)] = judgmentRecord(v.([]EvalResult)); return true })
		if len(values) == 0 {
			return nil, false
		}
		return values, true
	}
	v, ok := c.data[key]
	return v, ok
}
