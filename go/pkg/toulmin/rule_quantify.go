//ff:func feature=engine type=engine control=sequence
//ff:what quantify — isolate item evaluation and preserve rule identity
package toulmin

import "fmt"

func (r *Rule) quantify(mode, list, item string) *Rule {
	if list == "" || item == "" || r.quantifier != "" {
		panic("toulmin: expected one quantifier with nonempty list and item names")
	}
	r.quantifier = fmt.Sprintf("#%s(%q,%q)", mode, list, item)
	meta := &r.graph.rules[r.idx]
	fn := meta.Fn
	meta.memoKey = 0
	meta.Fn = func(ctx Context, b Backing) (float64, any) {
		return quantifyItems(ctx, b, mode, list, item, fn)
	}
	return r.refreshID()
}
