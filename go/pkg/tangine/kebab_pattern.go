//ff:type feature=engine type=model
//ff:what kebabPattern — lowercase kebab-case pattern for usage parameter names
package tangine

import "regexp"

// kebabPattern matches lowercase kebab-case names such as "user-id".
var kebabPattern = regexp.MustCompile(`^[a-z][a-z0-9]*(-[a-z0-9]+)*$`)
