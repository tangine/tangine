//ff:func feature=engine type=validator control=sequence
//ff:what OutSpec.Validate — requires a name and a ctx path of 1–2 non-empty steps
package tangine

import "fmt"

// Validate requires a name and a ctx path of 1–2 non-empty steps.
func (s OutSpec) Validate() error {
	if s.Name == "" {
		return fmt.Errorf("out spec: name is empty")
	}
	return validatePath("out", s.Name, s.Path)
}
