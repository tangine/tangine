//ff:func feature=engine type=validator control=iteration dimension=1
//ff:what Check — validates the Registry and verifies it matches the exported rule/do funcs in dir
package tangine

import (
	"errors"
	"fmt"
	"sort"
)

// Check runs Validate and then enforces R2 against the Go package in dir
// (non-test files): every exported top-level function with a rule or do
// signature must be in the Registry, and every Registry key must be such a
// function declared there. Call it from each package's test:
//
//	if err := Funcs.Check("."); err != nil { t.Fatal(err) }
func (r Registry) Check(dir string) error {
	declared, err := scanRuleDoFuncs(dir)
	if err != nil {
		return err
	}
	errs := []error{r.Validate()}
	for _, name := range declared {
		if _, ok := r[name]; !ok {
			errs = append(errs, fmt.Errorf("%s: exported rule/do func is missing from Funcs", name))
		}
	}
	keys := make([]string, 0, len(r))
	for name := range r {
		keys = append(keys, name)
	}
	sort.Strings(keys)
	for _, name := range keys {
		if !containsString(declared, name) {
			errs = append(errs, fmt.Errorf("%s: in Funcs but not an exported rule/do func of %s", name, dir))
		}
	}
	return errors.Join(errs...)
}
