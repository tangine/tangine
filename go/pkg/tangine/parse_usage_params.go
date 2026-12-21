//ff:func feature=engine type=parser control=iteration dimension=1
//ff:what parseUsageParams — parses a name→type map node into ordered, validated params
package tangine

import (
	"fmt"

	"go.yaml.in/yaml/v3"
)

// parseUsageParams reads a `name: GoType` map in source order, rejecting
// non-scalar entries, duplicate names, non-kebab names, and invalid types.
// The `in:` wildcard "*" (any input name) must be the section's only entry.
func parseUsageParams(section string, node yamlNode) ([]Param, error) {
	if node.Kind != yaml.MappingNode {
		return nil, fmt.Errorf("usage: %s must be a map of name: type", section)
	}
	params := []Param{}
	seen := map[string]bool{}
	for i := 0; i+1 < len(node.Content); i += 2 {
		k, v := node.Content[i], node.Content[i+1]
		if v.Kind != yaml.ScalarNode {
			return nil, fmt.Errorf("usage: %s.%s: type must be a string (quote types like \"[]T\" or \"*T\")", section, k.Value)
		}
		if seen[k.Value] {
			return nil, fmt.Errorf("usage: %s.%s: duplicate name", section, k.Value)
		}
		seen[k.Value] = true
		p := Param{Name: k.Value, Type: v.Value}
		if err := validateParam(section, p); err != nil {
			return nil, fmt.Errorf("usage: %s.%s: %w", section, k.Value, err)
		}
		params = append(params, p)
	}
	if seen[WildcardName] && len(params) > 1 {
		return nil, fmt.Errorf("usage: %s: %q (any input name) must be the only name", section, WildcardName)
	}
	return params, nil
}
