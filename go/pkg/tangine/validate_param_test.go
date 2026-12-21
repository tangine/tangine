//ff:func feature=engine type=validator control=iteration dimension=1
//ff:what TestValidateParam — kebab names and Go type expressions accepted, others rejected; "*" only in in:
package tangine

import "testing"

func TestValidateParam(t *testing.T) {
	good := []Param{{"a", "string"}, {"user-id", "int64"}, {"x2-y", "[]map[string]any"}, {"t", "*time.Time"}, {"*", "any"}}
	for _, p := range good {
		if err := validateParam("in", p); err != nil {
			t.Errorf("%v: %v", p, err)
		}
	}
	bad := []Param{{"userId", "string"}, {"a_b", "string"}, {"-a", "string"}, {"a-", "string"}, {"a", "[["}, {"a", "1"}, {"a", ""}, {"*", "1"}}
	for _, p := range bad {
		if err := validateParam("in", p); err == nil {
			t.Errorf("%v: want error", p)
		}
	}
	if err := validateParam("out", Param{"*", "any"}); err == nil {
		t.Error("out wildcard: want error")
	}
}
