//ff:func feature=engine type=model control=sequence
//ff:what plainContext.Set — writes to the map
package tangine

func (p plainContext) Set(key string, value any) { p.m[key] = value }
