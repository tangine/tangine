//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what validateClaim — require one terminal claim in the declared attack graph
package toulmin

import "fmt"

// Cyclic components have an exit by construction. A unique sink therefore
// connects every declared rule to the same claim, regardless of activation.
func (g *Graph) validateClaim(attackers map[string]bool) (int, error) {
	if g.wiringErr != nil {
		return 0, g.wiringErr
	}
	if len(g.rules) != len(g.roles) {
		return 0, fmt.Errorf("toulmin: graph %q contains duplicate rule registration", g.name)
	}
	claim, count := 0, 0
	for i, r := range g.rules {
		if _, ok := g.roles[r.Name]; !ok {
			return 0, fmt.Errorf("toulmin: graph %q contains an unresolved rule", g.name)
		}
		if !attackers[r.Name] {
			claim = i
			count++
		}
	}
	if count != 1 {
		return 0, fmt.Errorf("toulmin: graph %q requires exactly one claim, found %d terminal nodes", g.name, count)
	}
	r := g.rules[claim]
	if !isWarrant(attackers, r.Strength, r.Name) || g.roles[r.Name] != "rule" {
		return 0, fmt.Errorf("toulmin: graph %q requires a general rule as claim, got %s %q", g.name, g.roles[r.Name], shortName(r.Name))
	}
	return claim, nil
}
