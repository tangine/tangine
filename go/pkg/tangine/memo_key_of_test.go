//ff:func feature=engine type=util control=sequence
//ff:what TestMemoKeyOf — named funcs get their address; closures, method values and nil funcs get 0
package tangine

import (
	"reflect"
	"testing"
)

func TestMemoKeyOf(t *testing.T) {
	if k := memoKeyOf(MemoCountedRule); k == 0 || k != reflect.ValueOf(MemoCountedRule).Pointer() {
		t.Fatal("named func must be keyed by its address")
	}
	if memoKeyOf(func(Context, Backing) (float64, any) { return 1, nil }) != 0 {
		t.Fatal("closure must not be memoized")
	}
	if memoKeyOf(plainContext{}.Get) != 0 {
		t.Fatal("method value must not be memoized")
	}
	var nilFn func(Context, Backing) (float64, any)
	if memoKeyOf(nilFn) != 0 {
		t.Fatal("nil func must not be memoized")
	}
}
