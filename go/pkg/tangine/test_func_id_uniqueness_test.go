//ff:func feature=engine type=engine control=sequence
//ff:what TestFuncIDUniqueness — tests that different closures get distinct funcIDs
package tangine

import (
	"testing"
)

func TestFuncIDUniqueness(t *testing.T) {
	fn1 := func(ctx Context, backing Backing) (float64, any) { return 1, nil }
	fn2 := func(ctx Context, backing Backing) (float64, any) { return -1, nil }
	id1 := funcID(fn1)
	id2 := funcID(fn2)
	if id1 == id2 {
		t.Errorf("expected distinct funcIDs for different closures, both got %s", id1)
	}
}
