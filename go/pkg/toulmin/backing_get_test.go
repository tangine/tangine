//ff:func feature=engine type=util control=sequence
//ff:what TestBackingGet — literal, ctx path, nested CtxRef, unresolved top/nested CtxRef, out spec of same name ignored, missing name
package toulmin

import "testing"

func TestBackingGet(t *testing.T) {
	ctx := NewContext()
	ctx.Set("exam-list", []int{1})
	backing := Backing{OutSpec{Name: "list", Path: []string{"x"}}, InSpec{Name: "key", Value: "money"}, InSpec{Name: "list", Path: []string{"exam-list"}}}
	if v, ok := backing.Get(ctx, "key"); !ok || v != "money" {
		t.Fatalf("literal: %v %v", v, ok)
	}
	if v, ok := backing.Get(ctx, "list"); !ok || len(v.([]int)) != 1 {
		t.Fatalf("path: %v %v", v, ok)
	}
	nested := Backing{InSpec{Name: "opts", Value: map[string]any{"ids": []any{CtxRef{Path: []string{"exam-list"}}}}}}
	if v, ok := nested.Get(ctx, "opts"); !ok || len(v.(map[string]any)["ids"].([]any)[0].([]int)) != 1 {
		t.Fatalf("nested ref: %v %v", v, ok)
	}
	if _, ok := (Backing{InSpec{Name: "r", Value: CtxRef{Path: []string{"none"}}}}).Get(ctx, "r"); ok {
		t.Fatal("unresolved top-level ref found")
	}
	if v, ok := (Backing{InSpec{Name: "r", Value: []any{CtxRef{Path: []string{"none"}}}}}).Get(ctx, "r"); !ok || v.([]any)[0] != nil {
		t.Fatalf("unresolved nested ref: %v %v", v, ok)
	}
	if _, ok := backing.Get(ctx, "none"); ok {
		t.Fatal("missing name found")
	}
}
