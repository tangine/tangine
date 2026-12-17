//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestGraphEvaluateOptions — nil ctx and option errors fail; plain and Trace evaluations give the warrant verdict
package toulmin

import "testing"

func TestGraphEvaluateOptions(t *testing.T) {
	g := NewGraph("g")
	g.Rule(MemoCountedRule)
	if _, _, err := g.Evaluate(nil); err == nil {
		t.Fatal("nil ctx must fail")
	}
	if _, _, err := g.Evaluate(NewContext(), EvalOption{Method: EvalMethod(99)}); err == nil {
		t.Fatal("unsupported method must fail")
	}
	ctx := NewContext()
	ctx.Set("v", 0.5)
	for _, opt := range []EvalOption{{}, {Trace: true}} {
		r, _, err := g.Evaluate(ctx, opt)
		if err != nil || r != 0.5 {
			t.Fatalf("trace=%v: %#v %v", opt.Trace, r, err)
		}
	}
}
