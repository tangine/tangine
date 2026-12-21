//ff:func feature=engine type=model control=sequence
//ff:what Set — keep nested judgments and rule writes local
package tangine

func (c *tickContext) Set(key string, value any) { c.local[key] = value }
