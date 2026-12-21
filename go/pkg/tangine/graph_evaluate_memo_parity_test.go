//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestGraphEvaluateMemoParity — memo on or off gives identical results and traces over 125 fact combinations
package tangine

import "testing"

func TestGraphEvaluateMemoParity(t *testing.T) {
	values := []float64{-1, -0.5, 0, 0.5, 1}
	g := buildMemoGraph()
	for n := 0; n < 125; n++ {
		memo, plain := NewContext(), plainContext{m: map[string]any{}}
		for i, key := range []string{"w", "c", "d"} {
			f := values[n/[]int{1, 5, 25}[i]%5]
			memo.Set(key, f)
			plain.Set(key, f)
		}
		checkMemoParity(t, g, memo, plain)
	}
}
