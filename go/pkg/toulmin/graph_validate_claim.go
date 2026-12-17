//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what validateClaim — require one terminal claim in the declared attack DAG
package toulmin

import "fmt"

// In a finite DAG every path ends in a sink. A unique sink therefore
// connects every declared rule to the same claim, regardless of activation.
func (g *Graph) validateClaim(attackers map[string]bool) (int, error) {
	if g.wiringErr != nil {
		return 0, g.wiringErr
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
	if len(g.rules) != len(g.roles) {
		return 0, fmt.Errorf("toulmin: graph %q contains duplicate rule identities", g.name)
	}
	if count != 1 {
		return 0, fmt.Errorf("toulmin: graph %q requires exactly one claim, found %d terminal nodes", g.name, count)
	}
	if g.roles[g.rules[claim].Name] != "rule" {
		return 0, fmt.Errorf("toulmin: graph %q requires a general rule as claim, got %s %q", g.name, g.roles[g.rules[claim].Name], g.rules[claim].Name)
	}
	return claim, nil
}
