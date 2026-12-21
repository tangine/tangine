//ff:func feature=engine type=analyzer control=iteration dimension=1
//ff:what tangineQualifier — the name a file uses for the tangine package ("" inside tangine itself)
package tangine

import (
	"go/ast"
	"strconv"
)

// tangineQualifier returns the identifier that qualifies Context and Backing in
// f: the import name of the tangine package, "" when f is in package tangine,
// or "-" when f does not import it (so nothing matches).
func tangineQualifier(f *ast.File) string {
	if f.Name.Name == "tangine" {
		return ""
	}
	for _, imp := range f.Imports {
		path, _ := strconv.Unquote(imp.Path.Value)
		if path != tangineImportPath {
			continue
		}
		if imp.Name != nil {
			return imp.Name.Name
		}
		return "tangine"
	}
	return "-"
}
