//ff:func feature=engine type=model control=sequence
//ff:what TestOutSpecSpecName — "out:<name>"
package tangine

import "testing"

func TestOutSpecSpecName(t *testing.T) {
	if (OutSpec{Name: "total"}).SpecName() != "out:total" {
		t.Fatal("OutSpec SpecName wrong")
	}
}
