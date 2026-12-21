//ff:func feature=engine type=util control=sequence
//ff:what TestContainsString — present and absent strings
package tangine

import "testing"

func TestContainsString(t *testing.T) {
	if !containsString([]string{"a", "b"}, "b") || containsString([]string{"a"}, "c") || containsString(nil, "a") {
		t.Fatal("containsString wrong")
	}
}
