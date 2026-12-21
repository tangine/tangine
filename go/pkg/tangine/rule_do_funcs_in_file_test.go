//ff:func feature=engine type=analyzer control=sequence
//ff:what TestRuleDoFuncsInFile — keeps exported receiver-less rule/do funcs only
package tangine

import (
	"go/parser"
	"go/token"
	"reflect"
	"testing"
)

func TestRuleDoFuncsInFile(t *testing.T) {
	src := "package p\nimport \"" + tangineImportPath + "\"\n" +
		"var V = 1\n" +
		"func Do(c tangine.Context, s tangine.Backing) error { return nil }\n" +
		"func lower(c tangine.Context, s tangine.Backing) error { return nil }\n" +
		"type R struct{}\n" +
		"func (R) M(c tangine.Context, s tangine.Backing) error { return nil }\n" +
		"func Other(x int) error { return nil }\n"
	f, err := parser.ParseFile(token.NewFileSet(), "a.go", src, 0)
	if err != nil {
		t.Fatal(err)
	}
	if got := ruleDoFuncsInFile(f); !reflect.DeepEqual(got, []string{"Do"}) {
		t.Fatalf("got %v", got)
	}
}
