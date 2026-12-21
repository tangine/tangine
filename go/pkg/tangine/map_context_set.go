//ff:func feature=engine type=model control=sequence
//ff:what Set — stores a value in MapContext by key and forgets memoized rule results
package tangine

// The engine owns judgments. Attempts to overwrite it are ignored.
// Set stores a value in the context. Because rules read the context, Set
// also forgets every memoized rule result: the next evaluation recomputes.
func (c *MapContext) Set(key string, value any) {
	if key == "judgments" {
		return
	}
	c.data[key] = value
	c.memo.forget()
}
