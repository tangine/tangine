//ff:func feature=engine type=engine control=sequence
//ff:what TestPublishJudgment — preserve independent judgments, evidence, isolation and memoization
package toulmin

import "testing"

func TestPublishJudgment(t *testing.T) {
	ctx := NewContext()
	g := NewGraph("a")
	g.Rule(func(Context, Backing) (float64, any) { return 0.5, "first" })
	b := NewGraph("b")
	b.Rule(func(Context, Backing) (float64, any) { return -1, "second" })
	_, rs, err := g.evaluateRows(ctx, EvalOption{Trace: true})
	if err != nil {
		t.Fatal(err)
	}
	rs[0].Evidence = nil
	if _, _, err := b.Evaluate(ctx); err != nil {
		t.Fatal(err)
	}
	ctx.Set("judgments", nil)
	all, _ := ctx.Get("judgments")
	a := all.(map[string]any)["a"].(map[string]any)
	rows := a["results"].([]EvalResult)
	if a["verdict"] != 0.5 || len(rows) != 1 || rows[0].Evidence != "first" || len(rows[0].Trace) == 0 {
		t.Fatal(a)
	}
	v, ok := readRef(ctx, []string{"judgments", "b", "verdict"})
	if !ok || v != -1.0 {
		t.Fatal(v)
	}
}
