//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what newEvalContext — creates evalContext from rules and defeat edges
package toulmin

// newEvalContext builds an evalContext from rules and explicit defeat edges.
// If defeatEdges is nil, edges are derived from RuleMeta.Defeats (every such edge has force 1).
// Each explicit defeat edge's force is stored parallel to edges in forces.
// supersedes populates supersedeBy (target → superseders) for the post-hoc
// exclusion pass; supersede edges never enter the shunting traversal.
// Recursive permits rebuttal cycles only. Supersedes must remain acyclic.
func newEvalContext(rules []RuleMeta, defeatEdges []defeatEdge, supersedes []defeatEdge, roleMap map[string]string, method ...EvalMethod) (*evalContext, error) {
	ec := &evalContext{
		fnMap:         make(map[string]func(Context, Backing) (float64, any)),
		memoKeys:      make(map[string]uintptr),
		qualMap:       make(map[string]float64),
		strMap:        make(map[string]Strength),
		backingMap:    make(map[string]Backing),
		edges:         make(map[string][]string),
		ran:           make(map[string]bool),
		active:        make(map[string]bool),
		ruleVerdict:   make(map[string]float64),
		applicability: make(map[string]float64),
		supports:      make(map[string][]bool), hasSupport: make(map[string]bool),
		forces:       make(map[string][]float64),
		evidence:     make(map[string]any),
		verdictCache: make(map[string]float64),
		roleMap:      roleMap,
		supersedeBy:  make(map[string][]string),
		levelMap:     make(map[string]Level),
		levelSetMap:  make(map[string]bool),
	}
	for _, r := range rules {
		ec.fnMap[r.Name] = r.Fn
		ec.memoKeys[r.Name] = r.memoKey
		ec.qualMap[r.Name] = r.Qualifier
		ec.strMap[r.Name] = r.Strength
		ec.backingMap[r.Name] = r.Backing
		ec.levelMap[r.Name] = r.Level
		ec.levelSetMap[r.Name] = r.LevelSet
	}
	if err := validateEdges("attack", defeatEdges, ec.fnMap); err != nil {
		return nil, err
	}
	if err := validateEdges("supersede", supersedes, ec.fnMap); err != nil {
		return nil, err
	}
	if defeatEdges != nil {
		for _, d := range defeatEdges {
			ec.edges[d.to] = append(ec.edges[d.to], d.from)
			ec.supports[d.to] = append(ec.supports[d.to], d.support)
			if d.support && d.force > 0 {
				ec.hasSupport[d.to] = true
			}
			ec.forces[d.to] = append(ec.forces[d.to], d.force)
		}
	} else {
		buildEdgesFromRules(ec.edges, rules)
	}
	ec.attackerSet = buildAttackerSet(ec.edges)
	if len(method) > 0 && method[0] == Recursive {
		if err := ec.indexCycles(rules); err != nil {
			return nil, err
		}
	} else if err := DetectCycle(ec.edges); err != nil {
		return nil, err
	}
	for _, s := range supersedes {
		ec.supersedeBy[s.to] = append(ec.supersedeBy[s.to], s.from)
	}
	if err := detectSupersedeCycle(supersedes); err != nil {
		return nil, err
	}
	return ec, nil
}
