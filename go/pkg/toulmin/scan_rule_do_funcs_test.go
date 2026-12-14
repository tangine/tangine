//ff:func feature=engine type=analyzer control=iteration dimension=1
//ff:what TestScanRuleDoFuncs — scans non-test .go files, skips dirs/tests/others, reports errors
package toulmin

import (
	"os"
	"path/filepath"
	"reflect"
	"testing"
)

func TestScanRuleDoFuncs(t *testing.T) {
	dir := t.TempDir()
	imp := "package p\nimport t \"" + toulminImportPath + "\"\n"
	files := map[string]string{
		"b.go":      imp + "func B(c t.Context, s t.Backing) error { return nil }\n",
		"a.go":      imp + "func A(c t.Context, s t.Backing) (bool, any) { return true, nil }\n",
		"a_test.go": imp + "func T(c t.Context, s t.Backing) error { return nil }\n",
		"notes.txt": "func N() {}",
	}
	for name, src := range files {
		if err := os.WriteFile(filepath.Join(dir, name), []byte(src), 0o644); err != nil {
			t.Fatal(err)
		}
	}
	if err := os.Mkdir(filepath.Join(dir, "sub.go"), 0o755); err != nil {
		t.Fatal(err)
	}
	got, err := scanRuleDoFuncs(dir)
	if err != nil || !reflect.DeepEqual(got, []string{"A", "B"}) {
		t.Fatalf("got %v %v", got, err)
	}
	if err := os.WriteFile(filepath.Join(dir, "z.go"), []byte("package"), 0o644); err != nil {
		t.Fatal(err)
	}
	if _, err := scanRuleDoFuncs(dir); err == nil {
		t.Fatal("want parse error")
	}
	if _, err := scanRuleDoFuncs(filepath.Join(dir, "none")); err == nil {
		t.Fatal("want read error")
	}
}
