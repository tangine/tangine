//ff:func feature=engine type=validator control=iteration dimension=1
//ff:what TestValidateEntry — shape, key/name mismatch, bad usage, rule with out
package toulmin

import (
	"strings"
	"testing"
)

func TestValidateEntry(t *testing.T) {
	cases := []struct {
		name string
		e    FuncEntry
		msg  string
	}{
		{"RegDo", FuncEntry{Fn: RegDo, Usage: "out:\n  x: int64\n"}, ""},
		{"X", FuncEntry{Fn: func(Context, Backing) (any, error) { return nil, nil }}, "Fn must be"},
		{"Other", FuncEntry{Fn: RegDo}, "does not match"},
		{"RegDo", FuncEntry{Fn: RegDo, Usage: "in:\n  Bad: string\n"}, "kebab"},
		{"RegRule", FuncEntry{Fn: RegRule, Usage: "out:\n  x: int64\n"}, "rule has no out"},
	}
	for _, c := range cases {
		err := validateEntry(c.name, c.e)
		if c.msg == "" && err != nil || c.msg != "" && (err == nil || !strings.Contains(err.Error(), c.msg)) {
			t.Errorf("%s: want %q, got %v", c.name, c.msg, err)
		}
	}
}
