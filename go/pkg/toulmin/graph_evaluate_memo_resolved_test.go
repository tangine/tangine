//ff:func feature=engine type=engine control=sequence
//ff:what TestGraphEvaluateMemoResolved — inputs that resolve to equal values share one run; nested refs follow Set
package toulmin

import "testing"

func TestGraphEvaluateMemoResolved(t *testing.T) {
	ctx := NewContext()
	ctx.Set("user", map[string]any{"id": "u1"})
	ctx.Set("same", "u1")
	g := NewGraph("resolved")
	root := g.Rule(WarrantA)
	g.Rule(MemoCountedRule).With(InSpec{Name: "opts", Value: map[string]any{"user-id": CtxRef{Path: []string{"user", "id"}}}}).Attacks(root)
	g.Rule(MemoCountedRule).With(InSpec{Name: "opts", Value: map[string]any{"user-id": CtxRef{Path: []string{"same"}}}}).Attacks(root)
	g.Rule(MemoCountedRule).With(InSpec{Name: "opts", Value: map[string]any{"user-id": "u1"}}).Attacks(root)
	memoCalls.Store(0)
	if _, _, err := g.Evaluate(ctx); err != nil {
		t.Fatal(err)
	}
	if memoCalls.Load() != 1 {
		t.Fatalf("equal resolved inputs must share one run, got %d", memoCalls.Load())
	}
	ctx.Set("user", map[string]any{"id": "u2"})
	g.Evaluate(ctx)
	if memoCalls.Load() != 3 {
		t.Fatalf("after Set: u2 and u1 calls, got %d", memoCalls.Load())
	}
}
