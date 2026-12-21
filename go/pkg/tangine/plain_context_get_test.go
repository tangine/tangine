//ff:func feature=engine type=model control=sequence
//ff:what plainContext.Get — reads from the map
package tangine

func (p plainContext) Get(key string) (any, bool) {
	v, ok := p.m[key]
	return v, ok
}
