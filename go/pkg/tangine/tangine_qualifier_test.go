//ff:func feature=engine type=analyzer control=iteration dimension=1
//ff:what TestTangineQualifier — own package, default import, renamed import, and absent import
package tangine

import (
	"go/parser"
	"go/token"
	"testing"
)

func TestTangineQualifier(t *testing.T) {
	q := "\"" + tangineImportPath + "\""
	cases := map[string]string{
		"package tangine\n":                        "",
		"package p\nimport (\"fmt\"\n" + q + ")\n": "tangine",
		"package p\nimport tm " + q + "\n":         "tm",
		"package p\nimport \"fmt\"\n":              "-",
	}
	for src, want := range cases {
		f, err := parser.ParseFile(token.NewFileSet(), "a.go", src, parser.ImportsOnly)
		if err != nil {
			t.Fatal(err)
		}
		if got := tangineQualifier(f); got != want {
			t.Errorf("%q: got %q want %q", src, got, want)
		}
	}
}
