//ff:func feature=engine type=engine control=sequence
//ff:what TestRuleMemoForget — drops entries; a nil memo is a no-op
package tangine

import "testing"

func TestRuleMemoForget(t *testing.T) {
	var nilMemo *ruleMemo
	nilMemo.forget()
	m := newRuleMemo()
	m.claim(1, nil)
	m.forget()
	if len(m.entries) != 0 {
		t.Fatal("entries not dropped")
	}
}
