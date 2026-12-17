//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestGraphWiring — reject invalid edges even after a plan was cached
package toulmin

import "testing"

func TestGraphWiring(t *testing.T) {
	for name, wire := range map[string]func(*Rule, *Rule){
		"duplicate attack":    func(a, b *Rule) { b.Attacks(a, .5) },
		"duplicate supersede": func(a, b *Rule) { b.Supersedes(a); b.Supersedes(a) },
		"nil source":          func(a, b *Rule) { (*Rule)(nil).Attacks(a) },
		"nil target":          func(a, b *Rule) { b.Supersedes(nil) },
		"foreign":             func(a, b *Rule) { b.Attacks(NewGraph("g").Rule(WarrantA)) },
		"nil function":        func(a, b *Rule) { a.graph.Counter(nil).Attacks(a) },
		"duplicate":           func(a, b *Rule) { a.graph.Rule(WarrantA) },
		"nil subgraph":        func(a, b *Rule) { a.Run(nil) },
		"force":               func(a, b *Rule) { a.Attacks(b, 2) },
	} {
		t.Run(name, func(t *testing.T) {
			g := NewGraph("g")
			a := g.Rule(WarrantA)
			b := g.Counter(RebuttalB)
			b.Attacks(a)
			if _, _, err := g.Evaluate(NewContext()); err != nil {
				t.Fatal(err)
			}
			wire(a, b)
			for _, opt := range []EvalOption{{}, {Method: Recursive}} {
				if _, _, err := g.Evaluate(NewContext(), opt); err == nil {
					t.Fatal("Evaluate accepted invalid wiring")
				}
				if _, _, _, err := g.EvaluateTrace(NewContext(), opt); err == nil {
					t.Fatal("EvaluateTrace accepted invalid wiring")
				}
				if _, _, err := g.Run(NewContext(), opt); err == nil {
					t.Fatal("Run accepted invalid wiring")
				}
			}
		})
	}
}
