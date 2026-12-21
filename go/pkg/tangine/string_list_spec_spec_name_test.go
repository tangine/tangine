//ff:func feature=engine type=model control=sequence
//ff:what TestStringListSpecSpecName — StringListSpec.SpecName returns the name given to NewStringListSpec
package tangine

import "testing"

func TestStringListSpecSpecName(t *testing.T) {
	if got := NewStringListSpec("roles", []string{"admin"}).SpecName(); got != "roles" {
		t.Fatalf("SpecName() = %q, want %q", got, "roles")
	}
	if got := (StringListSpec{}).SpecName(); got != "" {
		t.Fatalf("zero SpecName() = %q, want empty", got)
	}
}
