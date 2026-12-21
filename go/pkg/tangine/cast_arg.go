//ff:func feature=engine type=util control=sequence
//ff:what castArg — asserts an input value to T, treating nil as T's zero value (OptArg; Arg rejects nil before)
package tangine

import "fmt"

// castArg asserts v to T; nil gives the zero value, any other mismatch an error.
func castArg[T any](name string, v any) (T, error) {
	var zero T
	if v == nil {
		return zero, nil
	}
	t, ok := v.(T)
	if !ok {
		return zero, fmt.Errorf("tangine: input %q: want %T, got %T", name, zero, v)
	}
	return t, nil
}
