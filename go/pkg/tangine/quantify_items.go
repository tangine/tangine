//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what quantifyItems — evaluate every item including after a decisive verdict to retain evidence and errors
package tangine

import (
	"context"
	"encoding/json"
	"fmt"
	"reflect"
)

// Stream judgments retain every result, even after a decisive score.
// Bound the number of results and cumulative JSON size of their evidence.
// Reject the whole judgment on overflow. The limits do not bound temporary
// allocations or data hidden from JSON by a custom evidence type.
func quantifyItems(ctx Context, b Backing, mode, list, item string, fn func(Context, Backing) (float64, any)) (float64, any) {
	raw, _ := ctx.Get(list)
	v := 1.0
	if mode == "Any" {
		v = -1
	}
	results := []EvalResult{}
	parent := GoContext(ctx)
	stream, streaming := raw.(func(context.Context, func(any) error) error)
	remaining := 16 << 20
	visit := func(value any) error {
		if err := parent.Err(); err != nil {
			return err
		}
		i := len(results)
		if streaming && i >= 65536 {
			return fmt.Errorf("%s[%d]: stream exceeds 65536 judgments", list, i)
		}
		child := &itemContext{parent, NewContext(), ctx}
		child.Set(item, value)
		score, evidence, err := safeCall(fn, child, b)
		if err != nil {
			return fmt.Errorf("%s[%d]: %w", list, i, err)
		}
		if streaming && evidence != nil {
			data, err := json.Marshal(evidence)
			if err != nil {
				return fmt.Errorf("%s[%d]: evidence: %w", list, i, err)
			}
			remaining -= len(data)
			if remaining < 0 {
				return fmt.Errorf("%s[%d]: stream evidence exceeds 16 MiB", list, i)
			}
		}
		results = append(results, EvalResult{Name: fmt.Sprintf("%s[%d]", list, i), Verdict: score, Applicability: (score + 1) / 2, Evidence: evidence})
		if mode == "All" {
			v = min(v, score)
		} else {
			v = max(v, score)
		}
		return nil
	}

	if streaming {
		if stream == nil {
			panic(fmt.Sprintf("%s: nil stream", list))
		}
		if err := parent.Err(); err != nil {
			panic(err)
		}
		if err := stream(parent, visit); err != nil {
			panic(fmt.Sprintf("%s: %v", list, err))
		}
		if err := parent.Err(); err != nil {
			panic(err)
		}
		return v, results
	}
	if err := parent.Err(); err != nil {
		panic(err)
	}
	xs := reflect.ValueOf(raw)
	if xs.Kind() != reflect.Slice && xs.Kind() != reflect.Array {
		panic(fmt.Sprintf("%s: %q must be a slice or array or stream", mode, list))
	}
	for i := 0; i < xs.Len(); i++ {
		if err := visit(xs.Index(i).Interface()); err != nil {
			panic(err)
		}
	}
	if err := parent.Err(); err != nil {
		panic(err)
	}
	return v, results
}
