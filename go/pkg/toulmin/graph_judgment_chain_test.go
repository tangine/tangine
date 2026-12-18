//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestGraphJudgmentChain — a second DAG reads the first claim as ground
package toulmin

import (
	"math"
	"testing"
)

func TestGraphJudgmentChain(t *testing.T) {
	for _, tc := range []struct{ input, want float64 }{{1, 2.0/float64(1.5) - 1}, {0.5, 0}, {0, 1.0/float64(1.5) - 1}} {
		ctx := NewContext()
		a := NewGraph("safe")
		root := a.Rule(func(Context, Backing) (float64, any) { return tc.input, "road" })
		a.Counter(func(Context, Backing) (float64, any) { return 1, "obstacle" }).Attacks(root, 0.5)
		if _, _, err := a.Evaluate(ctx, EvalOption{Trace: true}); err != nil {
			t.Fatal(err)
		}
		raw, _ := readRef(ctx, []string{"judgments", "safe", "results"})
		rows := raw.([]EvalResult)
		if len(rows) != 1 || math.Abs(rows[0].Verdict-tc.want) > 1e-12 || rows[0].Evidence != "road" || len(rows[0].Trace) == 0 {
			t.Fatal(rows)
		}
		b := NewGraph("move")
		b.Rule(func(c Context, _ Backing) (float64, any) {
			v, _ := readRef(c, []string{"judgments", "safe", "verdict"})
			return v.(float64), nil
		})
		if _, _, err := b.Evaluate(ctx); err != nil {
			t.Fatal(err)
		}
		for _, name := range []string{"safe", "move"} {
			if v, ok := readRef(ctx, []string{"judgments", name, "verdict"}); !ok || math.Abs(v.(float64)-tc.want) > 1e-12 {
				t.Fatalf("%s input=%v got %v want %v", name, tc.input, v, tc.want)
			}
		}
	}
}
