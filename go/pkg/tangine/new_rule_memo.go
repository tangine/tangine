//ff:func feature=engine type=engine control=sequence
//ff:what newRuleMemo — creates an empty rule result memo
package tangine

// newRuleMemo creates an empty rule result memo.
func newRuleMemo() *ruleMemo {
	return &ruleMemo{entries: make(map[uintptr][]*memoEntry)}
}
