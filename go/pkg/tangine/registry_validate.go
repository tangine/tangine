//ff:func feature=engine type=validator control=iteration dimension=1
//ff:what Validate — checks every Registry entry (shape, name, usage) and joins the errors
package tangine

import (
	"errors"
	"sort"
)

// Validate checks each entry: Fn is a rule or a do, the key is the Go function
// name of Fn, Usage parses with kebab-case names (or the lone `in:` wildcard
// "*", see ParseUsage) and Go types, and a rule has no `out:`. Errors are reported for all entries in key order.
func (r Registry) Validate() error {
	names := make([]string, 0, len(r))
	for name := range r {
		names = append(names, name)
	}
	sort.Strings(names)
	var errs []error
	for _, name := range names {
		if err := validateEntry(name, r[name]); err != nil {
			errs = append(errs, err)
		}
	}
	return errors.Join(errs...)
}
