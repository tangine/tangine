//ff:func feature=engine type=util control=sequence
//ff:what TestCastArg — nil gives zero, matching type passes, mismatch errors
package tangine

import "testing"

func TestCastArg(t *testing.T) {
	if v, err := castArg[string]("a", nil); err != nil || v != "" {
		t.Fatal("nil")
	}
	if v, err := castArg[string]("a", "x"); err != nil || v != "x" {
		t.Fatal("match")
	}
	if _, err := castArg[string]("a", 1); err == nil {
		t.Fatal("mismatch")
	}
}
