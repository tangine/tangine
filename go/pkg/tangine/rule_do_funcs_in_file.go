//ff:func feature=engine type=analyzer control=iteration dimension=1
//ff:what ruleDoFuncsInFile — names of exported top-level funcs in one file with a rule/do signature
package tangine

import "go/ast"

// ruleDoFuncsInFile returns the exported, receiver-less functions of f whose
// signature is a rule or a do.
func ruleDoFuncsInFile(f *ast.File) []string {
	qual := tangineQualifier(f)
	var names []string
	for _, d := range f.Decls {
		fd, ok := d.(*ast.FuncDecl)
		if !ok || fd.Recv != nil || !fd.Name.IsExported() {
			continue
		}
		if isRuleDoSignature(fd.Type, qual) {
			names = append(names, fd.Name.Name)
		}
	}
	return names
}
