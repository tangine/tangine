//ff:type feature=engine type=model
//ff:what yamlNode — alias for the YAML node pointer used by usage parsing
package tangine

import "go.yaml.in/yaml/v3"

// yamlNode is a parsed YAML node.
type yamlNode = *yaml.Node
