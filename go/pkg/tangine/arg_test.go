//ff:func feature=engine type=util control=iteration dimension=1
//ff:what TestArg — present value; missing input, absent path, nil value, unresolved CtxRef (top, in a map, in a slice) and wrong type are errors naming the input and reason
package tangine

import (
	"strings"
	"testing"
)

func TestArg(t *testing.T) {
	ctx := NewContext()
	ctx.Set("user", map[string]any{"id": int64(7), "nick": nil})
	ctx.Set("null", nil)
	ref := func(p ...string) CtxRef { return CtxRef{Path: p} }
	backing := Backing{
		InSpec{Name: "code", Value: int64(403)},
		InSpec{Name: "id", Path: []string{"user", "id"}},
		InSpec{Name: "gone", Path: []string{"user", "none"}},
		InSpec{Name: "null-path", Path: []string{"null"}},
		InSpec{Name: "null-field", Path: []string{"user", "nick"}},
		InSpec{Name: "null-lit"},
		InSpec{Name: "top-ref", Value: ref("none")},
		InSpec{Name: "top-ref-nil", Value: ref("user", "nick")},
		InSpec{Name: "map-ref", Value: map[string]any{"a": ref("user", "id"), "b": ref("x", "y")}},
		InSpec{Name: "slice-ref", Value: []any{ref("user", "id"), map[string]any{"c": ref("z")}}},
		InSpec{Name: "ok-ref", Value: map[string]any{"a": ref("user", "id"), "n": ref("user", "nick")}},
	}
	if v, err := Arg[int64](ctx, backing, "code"); err != nil || v != 403 {
		t.Fatalf("literal: %v %v", v, err)
	}
	if v, err := Arg[int64](ctx, backing, "id"); err != nil || v != 7 {
		t.Fatalf("path: %v %v", v, err)
	}
	if v, err := Arg[map[string]any](ctx, backing, "ok-ref"); err != nil || v["a"] != int64(7) || v["n"] != nil {
		t.Fatalf("resolved refs (a nested nil value is resolved): %v %v", v, err)
	}
	cases := []struct{ name, want string }{
		{"none", `missing input "none"`},
		{"gone", `missing input "gone": path user.none absent`},
		{"null-path", `input "null-path": nil value`},
		{"null-field", `input "null-field": nil value`},
		{"null-lit", `input "null-lit": nil value`},
		{"top-ref", `input "top-ref": unresolved ref none`},
		{"top-ref-nil", `input "top-ref-nil": nil value`},
		{"map-ref", `input "map-ref": unresolved ref x.y`},
		{"slice-ref", `input "slice-ref": unresolved ref z`},
		{"code", `input "code": want string, got int64`},
	}
	for _, c := range cases {
		if _, err := Arg[string](ctx, backing, c.name); err == nil || !strings.Contains(err.Error(), c.want) {
			t.Errorf("%s: got %v, want %q", c.name, err, c.want)
		}
	}
	multi := Backing{InSpec{Name: "m", Value: map[string]any{"b": ref("q"), "a": ref("p")}}}
	if _, err := Arg[any](ctx, multi, "m"); err == nil || !strings.Contains(err.Error(), "unresolved ref p, q") {
		t.Fatalf("multi: %v", err)
	}
}
