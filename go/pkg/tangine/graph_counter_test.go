//ff:func feature=engine type=engine control=sequence
//ff:what TestGraphCounter — registers the rule with its role and memo key; a duplicate registration returns an evaluation error
package tangine

import "testing"

func TestGraphCounter(t *testing.T) {
	g := NewGraph("g")
	r := g.Counter(MemoCountedRule)
	meta := g.rules[r.idx]
	if g.roles[r.id] != "counter" || meta.memoKey != memoKeyOf(MemoCountedRule) || meta.memoKey == 0 || meta.Qualifier != 1.0 {
		t.Fatalf("registration: %#v role %q", meta, g.roles[r.id])
	}
	g.Counter(MemoCountedRule)
	if _, _, err := g.Evaluate(NewContext()); err == nil {
		t.Fatalf("expected duplicate registration error, got %v", err)
	}
}
