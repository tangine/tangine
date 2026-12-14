//ff:func feature=engine type=engine control=sequence
//ff:what TestRuleMemoClaim — first claim owns; value-equal backing reuse; other backing or failed calls get a new entry
package toulmin

import (
	"errors"
	"testing"
)

func TestRuleMemoClaim(t *testing.T) {
	m := newRuleMemo()
	a, owner := m.claim(7, Backing{InSpec{Name: "x", Value: "1"}})
	if !owner {
		t.Fatal("first claim must own")
	}
	if b, owner := m.claim(7, Backing{InSpec{Name: "x", Value: "1"}}); owner || b != a {
		t.Fatal("value-equal backing must reuse the entry")
	}
	if c, owner := m.claim(7, Backing{InSpec{Name: "x", Value: "2"}}); !owner || c == a {
		t.Fatal("other backing must get a new entry")
	}
	m.settle(a, -1, nil, 0, errors.New("x"))
	if d, owner := m.claim(7, Backing{InSpec{Name: "x", Value: "1"}}); !owner || d == a {
		t.Fatal("a failed call must not be reused")
	}
}
