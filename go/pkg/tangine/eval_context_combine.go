//ff:func feature=engine type=engine control=sequence
//ff:what combine — evaluate a node at equilibrium
package tangine

func (ec *evalContext) combine(id string, eval func(string) float64) float64 {
	v, _ := ec.equilibrium(id, eval)
	return v
}
