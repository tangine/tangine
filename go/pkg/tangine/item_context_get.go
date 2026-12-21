//ff:func feature=engine type=model control=sequence
//ff:what Get — read the local scope before its parent
package tangine

func (c *itemContext) Get(key string) (any, bool) {
	if v, ok := c.MapContext.Get(key); ok {
		return v, true
	}
	return c.parent.Get(key)
}
