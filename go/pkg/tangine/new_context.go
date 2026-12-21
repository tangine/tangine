//ff:func feature=engine type=engine control=sequence
//ff:what NewContext — creates a new MapContext with an empty rule result memo
package tangine

// NewContext creates a new empty MapContext with an empty rule result memo.
func NewContext() *MapContext {
	return &MapContext{data: make(map[string]any), memo: newRuleMemo()}
}
