//ff:func feature=engine type=engine control=sequence
//ff:what TestMemoOf — MapContext and types embedding it carry a memo; other Contexts do not
package tangine

import (
	"context"
	"testing"
)

func TestMemoOf(t *testing.T) {
	c := NewContext()
	if memoOf(c) != c.memo || memoOf(c) == nil {
		t.Fatal("MapContext memo")
	}
	h := goContextHolder{Context: context.Background(), MapContext: c}
	if memoOf(h) != c.memo {
		t.Fatal("embedded MapContext memo")
	}
	if memoOf(plainContext{}) != nil {
		t.Fatal("plain Context must have no memo")
	}
}
