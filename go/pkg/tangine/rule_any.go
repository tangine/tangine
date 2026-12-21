//ff:func feature=engine type=engine control=sequence
//ff:what Any — aggregate the maximum item verdict
package tangine

// Any binds each element of ctx[list] to item in a fresh local scope.
// It returns the maximum verdict (-1 for an empty list) and ordered item results.
func (r *Rule) Any(list, item string) *Rule {
	return r.quantify("Any", list, item)
}
