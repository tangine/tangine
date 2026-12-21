//ff:func feature=engine type=analyzer control=iteration dimension=1
//ff:what scanRuleDoFuncs — lists exported rule/do-shaped top-level funcs in a package directory
package tangine

import (
	"go/parser"
	"go/token"
	"os"
	"path/filepath"
	"sort"
	"strings"
)

// scanRuleDoFuncs parses the non-test .go files in dir and returns, sorted,
// the names of exported top-level functions with a rule or do signature.
func scanRuleDoFuncs(dir string) ([]string, error) {
	entries, err := os.ReadDir(dir)
	if err != nil {
		return nil, err
	}
	fset := token.NewFileSet()
	var names []string
	for _, e := range entries {
		n := e.Name()
		if e.IsDir() || !strings.HasSuffix(n, ".go") || strings.HasSuffix(n, "_test.go") {
			continue
		}
		f, err := parser.ParseFile(fset, filepath.Join(dir, n), nil, parser.SkipObjectResolution)
		if err != nil {
			return nil, err
		}
		names = append(names, ruleDoFuncsInFile(f)...)
	}
	sort.Strings(names)
	return names, nil
}
