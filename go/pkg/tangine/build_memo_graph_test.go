//ff:func feature=engine type=engine control=sequence
//ff:what buildMemoGraph — test graph whose warrant, counter, except and defeater all use MemoReadRule
package tangine

// buildMemoGraph builds a graph of named rules (memoizable) with a second
// warrant that reuses the counter's rule and backing, so Trace mode revisits it.
func buildMemoGraph() *Graph {
	key := func(k string) Spec { return InSpec{Name: "key", Value: k} }
	g := NewGraph("memo")
	w := g.Rule(MemoReadRule).With(key("w")).Qualifier(0.9)
	c := g.Counter(MemoReadRule).With(key("c"))
	c.Attacks(w, 0.7)
	x := g.Except(MemoCountedRule)
	x.Attacks(w)
	g.Counter(MemoReadRule).With(key("d")).Attacks(x)
	v := g.Rule(MemoCountedBoolRule)
	c2 := g.Counter(MemoReadRule).With(key("c2")).With(key("c"))
	c2.Attacks(v)
	v.Attacks(w)
	return g
}
