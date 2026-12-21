//ff:func feature=engine type=util control=iteration dimension=1
//ff:what TestOptArg — missing input, absent path, nil value and unresolved top-level CtxRef give zero; nested unresolved refs are nil; wrong type is an error
package tangine

import "testing"

func TestOptArg(t *testing.T) {
	ctx := NewContext()
	ctx.Set("user", map[string]any{"id": int64(7), "nick": nil})
	ref := func(p ...string) CtxRef { return CtxRef{Path: p} }
	backing := Backing{
		InSpec{Name: "ttl", Value: int64(60)},
		InSpec{Name: "gone", Path: []string{"user", "none"}},
		InSpec{Name: "null-field", Path: []string{"user", "nick"}},
		InSpec{Name: "null-lit"},
		InSpec{Name: "top-ref", Value: ref("none")},
		InSpec{Name: "map-ref", Value: map[string]any{"a": ref("user", "id"), "b": ref("x")}},
		InSpec{Name: "slice-ref", Value: []any{ref("user", "id"), ref("x")}},
	}
	if v, err := OptArg[int64](ctx, backing, "ttl"); err != nil || v != 60 {
		t.Fatalf("present: %v %v", v, err)
	}
	for _, name := range []string{"none", "gone", "null-field", "null-lit", "top-ref"} {
		if v, err := OptArg[int64](ctx, backing, name); err != nil || v != 0 {
			t.Errorf("%s: %v %v", name, v, err)
		}
	}
	if v, err := OptArg[map[string]any](ctx, backing, "map-ref"); err != nil || v["a"] != int64(7) || v["b"] != nil {
		t.Fatalf("map ref: %v %v", v, err)
	}
	if v, err := OptArg[[]any](ctx, backing, "slice-ref"); err != nil || v[0] != int64(7) || v[1] != nil {
		t.Fatalf("slice ref: %v %v", v, err)
	}
	if _, err := OptArg[string](ctx, backing, "ttl"); err == nil {
		t.Fatal("want type error")
	}
}
