//ff:func feature=engine type=validator control=sequence
//ff:what validateEntry — checks one Registry entry's shape, name match, and usage
package tangine

import "fmt"

// validateEntry checks one entry; see Registry.Validate.
func validateEntry(name string, e FuncEntry) error {
	kind := KindOf(e.Fn)
	if kind == KindInvalid {
		return fmt.Errorf("%s: Fn must be func(Context, Backing) (float64, any) or func(Context, Backing) error ((bool, any) is deprecated)", name)
	}
	if got := FuncName(e.Fn); got != name {
		return fmt.Errorf("%s: key does not match function name %s", name, got)
	}
	u, err := ParseUsage(e.Usage)
	if err != nil {
		return fmt.Errorf("%s: %w", name, err)
	}
	if kind == KindRule && len(u.Out) > 0 {
		return fmt.Errorf("%s: a rule has no out", name)
	}
	return nil
}
