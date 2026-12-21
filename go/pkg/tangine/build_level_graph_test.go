//ff:func feature=engine type=engine control=sequence
//ff:what buildLevelGraph — test helper: builds the Level integration graph fixture
package tangine

func buildLevelGraph() *Graph {
	g := NewGraph("level")
	w := g.Rule(lvlWarrant)
	g.Counter(lvlCounter).Attacks(w)
	g.Except(lvlExcept).Attacks(w)
	g.Counter(lvlOverride).Level(Review).Attacks(w)
	g.Counter(lvlOptOut).Level(Unset).Attacks(w)
	g.Rule(lvlFact).Attacks(w)
	return g
}
