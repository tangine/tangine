//ff:func feature=engine type=validator control=sequence
//ff:what InSpec.Validate — requires a name and a ctx path of at most 2 non-empty steps
package tangine

import "fmt"

// Validate requires a name and, when Path is set, 1–2 non-empty steps.
func (s InSpec) Validate() error {
	if s.Name == "" {
		return fmt.Errorf("in spec: name is empty")
	}
	if len(s.Path) == 0 {
		return nil
	}
	return validatePath("in", s.Name, s.Path)
}
