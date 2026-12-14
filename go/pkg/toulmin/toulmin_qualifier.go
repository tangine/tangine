//ff:func feature=engine type=analyzer control=iteration dimension=1
//ff:what toulminQualifier — the name a file uses for the toulmin package ("" inside toulmin itself)
package toulmin

import (
	"go/ast"
	"strconv"
)

// toulminQualifier returns the identifier that qualifies Context and Backing in
// f: the import name of the toulmin package, "" when f is in package toulmin,
// or "-" when f does not import it (so nothing matches).
func toulminQualifier(f *ast.File) string {
	if f.Name.Name == "toulmin" {
		return ""
	}
	for _, imp := range f.Imports {
		path, _ := strconv.Unquote(imp.Path.Value)
		if path != toulminImportPath {
			continue
		}
		if imp.Name != nil {
			return imp.Name.Name
		}
		return "toulmin"
	}
	return "-"
}
