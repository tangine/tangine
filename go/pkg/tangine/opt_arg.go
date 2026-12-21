//ff:func feature=engine type=util control=sequence
//ff:what OptArg — reads an optional named input as type T (missing, absent path or nil → zero value)
package tangine

// OptArg is Arg for optional inputs: an input that is missing, whose ctx path
// (or top-level CtxRef) is absent, or whose value is nil yields T's zero
// value and no error — an optional input that is not given is its zero value,
// and null means not given. A CtxRef nested in the value whose path is absent
// is nil in it (see Backing.Get). A value of another type is still an error.
func OptArg[T any](ctx Context, backing Backing, name string) (T, error) {
	v, ok := backing.Get(ctx, name)
	if !ok {
		var zero T
		return zero, nil
	}
	return castArg[T](name, v)
}
