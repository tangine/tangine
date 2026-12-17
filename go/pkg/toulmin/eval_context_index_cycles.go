//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what indexCycles — identify rebuttal SCCs and the roots of the condensed graph
package toulmin

import (
	"fmt"
	"slices"
)

// Tarjan traversal follows dependencies (target to attacker). Only cyclic
// components need a solver. Exceptions outside them stay ordinary fixed gates.
func (ec *evalContext) indexCycles(rules []RuleMeta) error {
	ec.cycles = make(map[string]*rebuttalComponent)
	index, low := map[string]int{}, map[string]int{}
	onStack := map[string]bool{}
	var stack []string
	var visit func(string)
	visit = func(v string) {
		index[v] = len(index) + 1
		low[v] = index[v]
		stack = append(stack, v)
		onStack[v] = true
		for _, w := range ec.edges[v] {
			if index[w] == 0 {
				visit(w)
				low[v] = min(low[v], low[w])
			} else if onStack[w] {
				low[v] = min(low[v], index[w])
			}
		}
		if low[v] != index[v] {
			return
		}
		c := &rebuttalComponent{}
		for {
			w := stack[len(stack)-1]
			stack = stack[:len(stack)-1]
			onStack[w] = false
			c.ids = append(c.ids, w)
			if w == v {
				break
			}
		}
		if len(c.ids) == 1 && !slices.Contains(ec.edges[v], v) {
			return
		}
		for _, id := range c.ids {
			ec.cycles[id] = c
		}
	}
	for _, r := range rules {
		if index[r.Name] == 0 {
			visit(r.Name)
		}
	}
	for _, r := range rules {
		if ec.cycles[r.Name] != nil && ec.isExceptAttacker(r.Name) {
			return fmt.Errorf("toulmin: exception in defeat cycle at %q", r.Name)
		}
	}
	// Every member of a terminal cycle is a result. If any member
	// attacks another component the entire cycle is internal.
	internal := map[*rebuttalComponent]bool{}
	for to, froms := range ec.edges {
		target := ec.cycles[to]
		for _, from := range froms {
			c := ec.cycles[from]
			internal[c] = internal[c] || c != target
		}
	}
	for id, c := range ec.cycles {
		if !internal[c] {
			delete(ec.attackerSet, id)
		}
	}
	return nil
}
