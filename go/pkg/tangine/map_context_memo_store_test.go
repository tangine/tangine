//ff:func feature=engine type=engine control=sequence
//ff:what TestMapContextMemoStore — returns the memo NewContext created
package tangine

import "testing"

func TestMapContextMemoStore(t *testing.T) {
	c := NewContext()
	if c.memoStore() == nil || c.memoStore() != c.memo {
		t.Fatal("memo store")
	}
}
