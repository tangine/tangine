//ff:func feature=engine type=engine control=sequence
//ff:what register — keep rule positions stable until backing and quantifiers finalize identities
package tangine

import (
	"fmt"
)

func (g *Graph) register(fn any, role string, strength Strength) *Rule {
	wrapped := toRuleFunc(fn)
	if wrapped == nil {
		g.wiringErr = fmt.Errorf("tangine: graph %q fn must be func(Context, Backing)(float64, any) and non-nil", g.name)
		// Keep chained modifiers safe. The graph cannot execute with wiringErr set.
		wrapped = func(Context, Backing) (float64, any) { return 0, nil }
		fn = wrapped
	}
	id := ruleID(fn, nil)
	idx := len(g.rules)
	if g.roles == nil {
		g.roles = make(map[string]string)
	}
	g.rules = append(g.rules, RuleMeta{Name: id, Qualifier: 1, Strength: strength, Fn: wrapped, memoKey: memoKeyOf(fn)})
	g.roleByIndex = append(g.roleByIndex, role)
	g.roles[id] = role
	g.touch()
	return &Rule{id: id, graph: g, idx: idx, fn: fn}
}
