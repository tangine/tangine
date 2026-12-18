//ff:func feature=engine type=model control=iteration dimension=1
//ff:what Get — copy judgment records on read, preserving immutable evidence
package toulmin

import "maps"

func (c *tickContext) Get(key string) (any, bool) {
	v, ok := c.local[key]
	if !ok {
		return c.ground.Get(key)
	}
	records, ok := v.(map[string]any)
	if key != "judgments" || !ok {
		return v, true
	}
	out := maps.Clone(records)
	for name, item := range records {
		if r, ok := item.(map[string]any); ok {
			rows, hasRows := r["results"].([]EvalResult)
			verdict, hasVerdict := r["verdict"].(float64)
			if hasRows && hasVerdict {
				out[name] = judgmentRecord(verdict, rows)
			} else {
				out[name] = maps.Clone(r)
			}
		}
	}
	return out, true
}
