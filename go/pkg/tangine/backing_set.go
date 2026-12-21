//ff:func feature=engine type=util control=iteration dimension=1
//ff:what Backing.Set — writes a named output to the ctx path its OutSpec gives (no OutSpec: no-op)
package tangine

// Set writes v to the ctx path of the OutSpec named name. When the caller
// declared no such output, Set does nothing and returns nil — the call site,
// not the function, decides what is written. See writePath for 2 steps.
func (s Backing) Set(ctx Context, name string, v any) error {
	for _, sp := range s {
		out, isOut := sp.(OutSpec)
		if !isOut || out.Name != name {
			continue
		}
		if err := out.Validate(); err != nil {
			return err
		}
		return writePath(ctx, out.Path, v)
	}
	return nil
}
