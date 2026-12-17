//ff:func feature=engine type=validator control=iteration dimension=1
//ff:what validateEdges — reject duplicate and unresolved directed edges before graph traversal
package toulmin

import "fmt"

func validateEdges(kind string, edges []defeatEdge, rules map[string]func(Context, Backing) (float64, any)) error {
	seen := make(map[[2]string]bool, len(edges))
	for _, edge := range edges {
		key := [2]string{edge.from, edge.to}
		if _, ok := rules[edge.from]; !ok {
			return fmt.Errorf("toulmin: unknown %s source %q", kind, edge.from)
		}
		if _, ok := rules[edge.to]; !ok {
			return fmt.Errorf("toulmin: unknown %s target %q", kind, edge.to)
		}
		if seen[key] {
			return fmt.Errorf("toulmin: duplicate %s edge %q -> %q", kind, edge.from, edge.to)
		}
		seen[key] = true
	}
	return nil
}
