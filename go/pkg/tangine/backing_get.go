//ff:func feature=engine type=util control=sequence
//ff:what Backing.Get — reads a named input: from ctx when it has a path, else its literal with nested CtxRefs resolved
package tangine

// Get returns the input named name: read from ctx (1–2 steps, see readPath)
// when its InSpec has a Path, otherwise the literal Value with every CtxRef
// inside it resolved against ctx now (see resolveRefs; the stored Value is
// left untouched). ok is false when no InSpec has that name, its ctx path is
// absent, or its Value is a CtxRef whose path is absent. A nested CtxRef
// whose path is absent is nil in the result and ok stays true; a nil value
// is returned with ok true (Arg rejects both, OptArg reads nil as zero).
func (s Backing) Get(ctx Context, name string) (any, bool) {
	in, found := s.input(name)
	if !found {
		return nil, false
	}
	v, ok, _ := in.resolve(ctx)
	return v, ok
}
