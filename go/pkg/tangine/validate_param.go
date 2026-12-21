//ff:func feature=engine type=validator control=selection
//ff:what validateParam — checks a param name is kebab-case (or the in: wildcard "*") and its type is a Go type expression
package tangine

import (
	"fmt"
	"go/parser"
)

// validateParam rejects names that are not lowercase kebab-case and types
// that do not parse as a Go type expression. The wildcard name "*" skips the
// kebab check but is allowed only in the `in:` section.
func validateParam(section string, p Param) error {
	switch {
	case p.Name == WildcardName && section != "in":
		return fmt.Errorf("name %q (any input name) is allowed only in in:", WildcardName)
	case p.Name != WildcardName && !kebabPattern.MatchString(p.Name):
		return fmt.Errorf("name must be lowercase kebab-case")
	}
	expr, err := parser.ParseExpr(p.Type)
	if err != nil || !isTypeExpr(expr) {
		return fmt.Errorf("type %q is not a Go type", p.Type)
	}
	return nil
}
