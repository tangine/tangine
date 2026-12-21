//ff:func feature=engine type=validator control=sequence
//ff:what TestRegistryValidate — valid registry (incl. in: wildcard) passes; every bad entry is reported in key order
package tangine

import (
	"strings"
	"testing"
)

func TestRegistryValidate(t *testing.T) {
	ok := Registry{
		"RegRule": {Fn: RegRule, Usage: "in:\n  a: string\n"},
		"RegBool": {Fn: RegBool, Usage: "in:\n  \"*\": any\n"},
		"RegDo":   {Fn: RegDo, Usage: "in:\n  a: string\nout:\n  a: int64\n"},
	}
	if err := ok.Validate(); err != nil {
		t.Fatalf("valid registry: %v", err)
	}
	bad := Registry{"B": {Fn: 1}, "A": {Fn: RegDo}}
	err := bad.Validate()
	if err == nil || strings.Index(err.Error(), "A:") > strings.Index(err.Error(), "B:") {
		t.Fatalf("want both errors in key order, got %v", err)
	}
}
