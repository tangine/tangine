//ff:func feature=engine type=validator control=sequence
//ff:what TestValidatePath — 1 and 2 steps valid; 0, 3, and empty steps invalid
package tangine

import "testing"

func TestValidatePath(t *testing.T) {
	if validatePath("in", "a", []string{"x"}) != nil || validatePath("in", "a", []string{"x", "y"}) != nil {
		t.Fatal("valid paths rejected")
	}
	if validatePath("in", "a", nil) == nil || validatePath("in", "a", []string{"x", "y", "z"}) == nil || validatePath("in", "a", []string{"x", ""}) == nil {
		t.Fatal("invalid paths accepted")
	}
}
