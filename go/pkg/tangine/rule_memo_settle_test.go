//ff:func feature=engine type=engine control=sequence
//ff:what TestRuleMemoSettle — stores the result and closes done; an error marks the entry failed
package tangine

import (
	"errors"
	"testing"
)

func TestRuleMemoSettle(t *testing.T) {
	m := newRuleMemo()
	e, _ := m.claim(1, nil)
	m.settle(e, 0.5, "ev", 3, nil)
	<-e.done
	if e.verdict != 0.5 || e.evidence != "ev" || e.dur != 3 || e.err != nil || e.failed {
		t.Fatalf("got %#v", e)
	}
	f, _ := m.claim(2, nil)
	m.settle(f, -1, nil, 0, errors.New("bad"))
	<-f.done
	if !f.failed || f.err == nil {
		t.Fatalf("got %#v", f)
	}
}
