//ff:func feature=engine type=validator control=iteration dimension=1
//ff:what validatePath — checks a ctx path has 1–2 steps and no empty step
package tangine

import "fmt"

// validatePath checks that path has 1 or 2 steps, none empty.
func validatePath(kind, name string, path []string) error {
	if kind == "out" && len(path) > 0 && path[0] == "judgments" {
		return fmt.Errorf("judgments is read-only")
	}
	if len(path) < 1 || len(path) > 2 {
		return fmt.Errorf("%s spec %q: path must have 1 or 2 steps, got %d", kind, name, len(path))
	}
	for _, step := range path {
		if step == "" {
			return fmt.Errorf("%s spec %q: empty path step", kind, name)
		}
	}
	return nil
}
