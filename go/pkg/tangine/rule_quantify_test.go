//ff:func feature=engine type=engine control=sequence
//ff:what TestQuantifiers — check isolation, min/max, evidence, empty inputs and errors
package tangine

import "testing"

func TestQuantifiers(t *testing.T) {
	ctx := NewContext()
	ctx.Set("factor", 1.0)
	ctx.Set("x", 99)
	score := func(c Context, b Backing) (float64, any) {
		x, _ := c.Get("x")
		f, _ := c.Get("factor")
		c.Set("factor", 0.0)
		return x.(float64) * f.(float64), x
	}
	g := NewGraph("q")
	g.Rule(score).All("xs", "x")
	other := NewGraph("any")
	other.Rule(score).Any("xs", "x")
	ctx.Set("xs", []float64{.25, .75})
	_, got, err := g.evaluateRows(ctx, EvalOption{Trace: true})
	v, _, otherErr := other.Evaluate(ctx)
	if otherErr != nil || v != .75 || err != nil || len(got) != 1 || got[0].Verdict != .25 || got[0].Evidence.([]EvalResult)[1].Evidence != .75 {
		t.Fatalf("%+v %v", got, err)
	}
	if x, _ := ctx.Get("x"); x != 99 {
		t.Fatal(x)
	}
	ctx.Set("xs", []float64(nil))
	_, got, err = g.evaluateRows(ctx, EvalOption{Trace: true})
	if err != nil || len(got) != 1 || got[0].Verdict != 1 {
		t.Fatalf("%+v %v", got, err)
	}
	ctx.Set("xs", []float64{1, 2})
	if _, _, err = g.Evaluate(ctx); err == nil {
		t.Fatal("masked invalid verdict")
	}
	ctx.Set("xs", false)
	if _, _, err = g.Evaluate(ctx); err == nil {
		t.Fatal("invalid collection")
	}
}
