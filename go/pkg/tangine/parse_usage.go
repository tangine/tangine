//ff:func feature=engine type=parser control=iteration dimension=1
//ff:what ParseUsage — parses a usage YAML string into ordered in/out parameter lists
package tangine

import (
	"fmt"

	"go.yaml.in/yaml/v3"
)

// ParseUsage parses a FuncEntry.Usage YAML document. The top level is a map
// with only the keys `in` and `out`; each is a map from a kebab-case name to a
// Go type name. Type names that YAML would misread (starting with `[` or `*`)
// must be quoted. An empty string is an empty Usage. The quoted name "*" in
// `in:` (`"*": any`) is a wildcard: the function takes any input names (each
// of that type), so call sites' input names are not checked; it must be the
// only `in:` entry and is parsed as Param{Name: "*"}.
func ParseUsage(s string) (Usage, error) {
	var u Usage
	var doc yaml.Node
	if err := yaml.Unmarshal([]byte(s), &doc); err != nil {
		return u, fmt.Errorf("usage: %w", err)
	}
	if len(doc.Content) == 0 {
		return u, nil
	}
	root := doc.Content[0]
	if root.Kind != yaml.MappingNode {
		return u, fmt.Errorf("usage: top level must be a map with in/out")
	}
	for i := 0; i+1 < len(root.Content); i += 2 {
		if err := parseUsageSection(&u, root.Content[i].Value, root.Content[i+1]); err != nil {
			return Usage{}, err
		}
	}
	return u, nil
}
