//ff:func feature=engine type=validator control=iteration dimension=1
//ff:what TestRegistryCheck — matching registry passes; missing, extra, invalid, and scan errors fail
package tangine

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestRegistryCheck(t *testing.T) {
	dir := t.TempDir()
	src := "package p\nimport \"" + tangineImportPath + "\"\n" +
		"func RegRule(ctx tangine.Context, backing tangine.Backing) (float64, any) { return 1, nil }\n" +
		"func RegDo(ctx tangine.Context, backing tangine.Backing) error { return nil }\n"
	if err := os.WriteFile(filepath.Join(dir, "a.go"), []byte(src), 0o644); err != nil {
		t.Fatal(err)
	}
	full := Registry{"RegRule": {Fn: RegRule}, "RegDo": {Fn: RegDo}}
	if err := full.Check(dir); err != nil {
		t.Fatalf("matching registry: %v", err)
	}
	err := Registry{"RegRule": {Fn: RegRule}, "RegBool": {Fn: RegBool, Usage: "x: 1"}}.Check(dir)
	for _, msg := range []string{"RegDo: exported rule/do func is missing", "RegBool: in Funcs but not", "RegBool: usage"} {
		if err == nil || !strings.Contains(err.Error(), msg) {
			t.Errorf("want %q in %v", msg, err)
		}
	}
	if err := full.Check(filepath.Join(dir, "missing")); err == nil {
		t.Fatal("want scan error")
	}
}
