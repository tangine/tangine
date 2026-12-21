//ff:func feature=engine type=engine control=sequence
//ff:what TestNewRuleMemo — an empty memo with an entries map
package tangine

import "testing"

func TestNewRuleMemo(t *testing.T) {
	m := newRuleMemo()
	if m.entries == nil || len(m.entries) != 0 {
		t.Fatalf("got %#v", m.entries)
	}
}
