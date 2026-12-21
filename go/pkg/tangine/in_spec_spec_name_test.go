//ff:func feature=engine type=model control=sequence
//ff:what TestInSpecSpecName — in and out backing of one name get distinct SpecNames
package tangine

import "testing"

func TestInSpecSpecName(t *testing.T) {
	if (InSpec{Name: "a"}).SpecName() != "in:a" || (InSpec{Name: "a"}).SpecName() == (OutSpec{Name: "a"}).SpecName() {
		t.Fatal("InSpec SpecName wrong")
	}
}
