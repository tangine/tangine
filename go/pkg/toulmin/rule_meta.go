//ff:type feature=rule type=model
//ff:what RuleMeta — rule metadata (name, qualifier, strength, defeats, backing, fn)
package toulmin

// RuleMeta holds a rule's metadata and its verdict-returning evaluation function.
type RuleMeta struct {
	Name      string
	Qualifier float64
	Strength  Strength
	Defeats   []string
	Specs     Backing
	Grounds   []string                                          // ground fact names this rule's Fn resolves at eval time (audit metadata only; engine does not resolve/cache)
	Fn        func(ctx Context, backing Backing) (float64, any) // verdict v in [-1, 1]; deprecated (bool, any) rules are wrapped by toRuleFunc

	Level    Level // crisp reporting level (Unset unless set)
	LevelSet bool  // true once Rule.Level was called; explicit value wins over role default

	RunOn NodeHandler // run handler, fires on Active (nil allowed)

	RunGraph *Graph // sub-graph to Run when this node is Active (nil allowed)

	memoKey uintptr // memo identity of the registered function (memoKeyOf); 0 = never memoized
}
