//ff:func feature=engine type=analyzer control=selection
//ff:what isRuleDoSignature — reports whether a func type is (Context, Backing) → (float64|bool, any) or error (bool deprecated)
package toulmin

import "go/ast"

// isRuleDoSignature reports whether ft takes (Context, Backing) and returns
// (float64, any), (bool, any), or error. qual qualifies Context and Backing.
// The (bool, any) rule form is deprecated (use (float64, any)) and is
// removed in the next cleanup.
func isRuleDoSignature(ft *ast.FuncType, qual string) bool {
	params := fieldTypes(ft.Params)
	if len(params) != 2 || !isQualified(params[0], qual, "Context") || (!isQualified(params[1], qual, "Backing") && !isQualified(params[1], qual, "Specs")) {
		return false
	}
	results := fieldTypes(ft.Results)
	switch len(results) {
	case 1:
		return isIdent(results[0], "error")
	case 2:
		return (isIdent(results[0], "float64") || isIdent(results[0], "bool")) && isAnyType(results[1])
	default:
		return false
	}
}
