//ff:func feature=engine type=engine control=sequence
//ff:what All — aggregate the minimum item verdict
package tangine

// All binds each element of ctx[list] to item in a fresh local scope.
// It returns the minimum verdict (+1 for an empty list) and ordered item results.
func (r *Rule) All(list, item string) *Rule {
	return r.quantify("All", list, item)
}
