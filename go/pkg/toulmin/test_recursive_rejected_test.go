//ff:func feature=engine type=engine control=sequence
//ff:what TestRecursiveRejected — cycles through exception gates and priorities remain invalid
package toulmin

import "testing"

func TestRecursiveRejected(t *testing.T) {
	g := NewGraph("blocked")
	a, b := g.Rule(WarrantA), g.Except(RebuttalB)
	a.Attacks(b)
	b.Attacks(a)
	a.Attacks(g.Rule(DefeaterC))
	if _, _, err := g.Evaluate(NewContext(), EvalOption{Method: Recursive}); err == nil {
		t.Fatal("exception cycle accepted")
	}
	g = NewGraph("priority")
	a, b = g.Rule(WarrantA), g.Rule(RebuttalB)
	b.Attacks(a)
	a.Supersedes(b)
	b.Supersedes(a)
	if _, _, err := g.Evaluate(NewContext(), EvalOption{Method: Recursive}); err == nil {
		t.Fatal("priority cycle accepted")
	}
}
