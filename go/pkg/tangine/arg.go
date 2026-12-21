//ff:func feature=engine type=util control=sequence
//ff:what Arg — reads a required named input as type T (missing, nil, unresolved CtxRef or wrong type is an error)
package tangine

import (
	"fmt"
	"sort"
	"strings"
)

// Arg reads the required input name (see Backing.Get) as T. It is an error
// when no InSpec has that name or its ctx path is absent ("missing"), when a
// CtxRef in its Value, at any depth, does not resolve ("unresolved ref
// <path>"), when the value is nil (JSON null, SQL NULL — "nil value"), or
// when it is not a T. Numeric literals arrive as int64. A function for which
// nil is a meaningful input reads it with Backing.Get instead.
func Arg[T any](ctx Context, backing Backing, name string) (T, error) {
	var zero T
	in, found := backing.input(name)
	if !found {
		return zero, fmt.Errorf("tangine: missing input %q", name)
	}
	v, ok, missing := in.resolve(ctx)
	if len(missing) > 0 {
		sort.Strings(missing)
		return zero, fmt.Errorf("tangine: input %q: unresolved ref %s", name, strings.Join(missing, ", "))
	}
	if !ok {
		return zero, fmt.Errorf("tangine: missing input %q: path %s absent", name, strings.Join(in.Path, "."))
	}
	if v == nil {
		return zero, fmt.Errorf("tangine: input %q: nil value", name)
	}
	return castArg[T](name, v)
}
