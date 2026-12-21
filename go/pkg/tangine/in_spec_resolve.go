//ff:func feature=engine type=util control=sequence
//ff:what InSpec.resolve — the input's current value: its ctx path read, or its literal with CtxRefs resolved (unresolved paths listed)
package tangine

// resolve returns the value this input has in ctx now. ok is false when its
// Path is absent, or when its Value is itself a CtxRef whose path is absent
// (a top-level reference is a path). missing lists the paths ("a.b") of the
// CtxRefs in Value that did not resolve; a nested one is nil in the copy.
func (s InSpec) resolve(ctx Context) (v any, ok bool, missing []string) {
	if len(s.Path) > 0 {
		v, ok = readPath(ctx, s.Path)
		return v, ok, nil
	}
	v, _ = resolveRefs(ctx, s.Value, &missing)
	_, isRef := s.Value.(CtxRef)
	return v, !isRef || len(missing) == 0, missing
}
