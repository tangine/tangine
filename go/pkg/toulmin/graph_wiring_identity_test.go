//ff:func feature=engine type=engine control=sequence
//ff:what TestGraphWiringIdentity — backing disambiguates the same function across roles
package toulmin

import "testing"

func TestGraphWiringIdentity(t *testing.T) {
	g := NewGraph("g")
	a := g.Rule(WarrantA)
	b := g.Counter(WarrantA)
	b.Attacks(a)
	if _, _, err := g.Evaluate(NewContext()); err == nil {
		t.Fatal("accepted ambiguous identity")
	}
	b.With(&testSpec{Value: "counter"})
	if _, _, err := g.Evaluate(NewContext()); err != nil {
		t.Fatal(err)
	}
	if g.roles[a.id] != "rule" || g.roles[b.id] != "counter" || g.defeats[0].from != b.id || g.defeats[0].to != a.id {
		t.Fatal("modifier changed another registration")
	}
}
