//ff:func feature=engine type=parser control=iteration dimension=1
//ff:what TestParseUsageSection — in/out sections, duplicates of each, unknown key, bad params
package tangine

import (
	"strings"
	"testing"
)

func TestParseUsageSection(t *testing.T) {
	cases := map[string]string{
		"in: {}\nin: {}":        "duplicate \"in\"",
		"out: {}\nout: {}":      "duplicate \"out\"",
		"in: {}\nout: {}\nx: 1": "unknown key \"x\"",
		"out: 3":                "must be a map",
	}
	for src, msg := range cases {
		if _, err := ParseUsage(src); err == nil || !strings.Contains(err.Error(), msg) {
			t.Errorf("%q: want %q, got %v", src, msg, err)
		}
	}
	u, err := ParseUsage("out:\n  a: int64\nin:\n  b: string\n")
	if err != nil || u.Out[0].Name != "a" || u.In[0].Name != "b" {
		t.Fatalf("got %#v %v", u, err)
	}
}
