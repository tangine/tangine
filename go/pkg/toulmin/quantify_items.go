//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what quantifyItems — evaluate every item including after a decisive verdict to retain evidence and errors
package toulmin

import (
	"fmt"
	"reflect"
)

func quantifyItems(ctx Context, b Backing, mode, list, item string, fn func(Context, Backing) (float64, any)) (float64, any) {
	raw, _ := ctx.Get(list)
	xs := reflect.ValueOf(raw)
	if xs.Kind() != reflect.Slice && xs.Kind() != reflect.Array {
		panic(fmt.Sprintf("%s: %q must be a slice or array", mode, list))
	}
	v := 1.0
	if mode == "Any" {
		v = -1
	}
	results := make([]EvalResult, xs.Len())
	for i := range results {
		child := &itemContext{GoContext(ctx), NewContext(), ctx}
		child.Set(item, xs.Index(i).Interface())
		score, evidence, err := safeCall(fn, child, b)
		if err != nil {
			panic(fmt.Sprintf("%s[%d]: %v", list, i, err))
		}
		results[i] = EvalResult{Name: fmt.Sprintf("%s[%d]", list, i), Verdict: score, Applicability: (score + 1) / 2, Evidence: evidence}
		if mode == "All" {
			v = min(v, score)
		} else {
			v = max(v, score)
		}
	}
	return v, results
}
