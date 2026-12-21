//ff:func feature=engine type=parser control=iteration dimension=1
//ff:what TestParseUsage — valid in/out parsing in order and each top-level error
package tangine

import (
	"reflect"
	"strings"
	"testing"
)

func TestParseUsage(t *testing.T) {
	u, err := ParseUsage("in:\n  list: \"[]map[string]any\"\n  key: string\nout:\n  total: int64\n")
	want := Usage{In: []Param{{"list", "[]map[string]any"}, {"key", "string"}}, Out: []Param{{"total", "int64"}}}
	if err != nil || !reflect.DeepEqual(u, want) {
		t.Fatalf("got %#v, %v", u, err)
	}
	if u, err := ParseUsage(""); err != nil || u.In != nil || u.Out != nil {
		t.Fatalf("empty: %#v %v", u, err)
	}
	bad := map[string]string{
		"in: [":            "usage:",
		"just text":        "top level",
		"foo: {}":          "unknown key",
		"in:\n  A: string": "kebab",
	}
	for src, msg := range bad {
		if _, err := ParseUsage(src); err == nil || !strings.Contains(err.Error(), msg) {
			t.Errorf("%q: want %q, got %v", src, msg, err)
		}
	}
}
