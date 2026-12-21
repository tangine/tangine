//ff:func feature=engine type=validator control=sequence
//ff:what TestOutSpecValidate — path required; empty name rejected
package tangine

import "testing"

func TestOutSpecValidate(t *testing.T) {
	if err := (OutSpec{Name: "a", Path: []string{"a", "b"}}).Validate(); err != nil {
		t.Fatal(err)
	}
	if (OutSpec{Path: []string{"a"}}).Validate() == nil || (OutSpec{Name: "a"}).Validate() == nil {
		t.Fatal("want errors")
	}
}
