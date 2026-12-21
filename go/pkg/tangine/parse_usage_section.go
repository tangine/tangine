//ff:func feature=engine type=parser control=selection
//ff:what parseUsageSection — parses one top-level usage key (in or out) into u
package tangine

import "fmt"

// parseUsageSection fills u.In or u.Out from the map node under key.
func parseUsageSection(u *Usage, key string, node yamlNode) error {
	switch key {
	case "in", "out":
		if (key == "in" && u.In != nil) || (key == "out" && u.Out != nil) {
			return fmt.Errorf("usage: duplicate %q", key)
		}
		params, err := parseUsageParams(key, node)
		if err != nil {
			return err
		}
		if key == "in" {
			u.In = params
		} else {
			u.Out = params
		}
		return nil
	default:
		return fmt.Errorf("usage: unknown key %q (want in or out)", key)
	}
}
