//ff:func feature=engine type=util control=sequence
//ff:what TestInSpecResolve — path read (present/absent), literal with resolved refs, unresolved top-level and nested refs listed
package tangine

import (
	"reflect"
	"testing"
)

func TestInSpecResolve(t *testing.T) {
	ctx := NewContext()
	ctx.Set("k", "v")
	if v, ok, miss := (InSpec{Name: "a", Path: []string{"k"}}).resolve(ctx); !ok || v != "v" || miss != nil {
		t.Fatal("path")
	}
	if _, ok, _ := (InSpec{Name: "a", Path: []string{"none"}}).resolve(ctx); ok {
		t.Fatal("absent path")
	}
	if v, ok, miss := (InSpec{Name: "a", Value: []any{CtxRef{Path: []string{"k"}}}}).resolve(ctx); !ok || v.([]any)[0] != "v" || miss != nil {
		t.Fatal("literal with ref")
	}
	if v, ok, miss := (InSpec{Name: "a", Value: CtxRef{Path: []string{"none", "x"}}}).resolve(ctx); ok || v != nil || !reflect.DeepEqual(miss, []string{"none.x"}) {
		t.Fatalf("top-level unresolved: %v %v %v", v, ok, miss)
	}
	if v, ok, miss := (InSpec{Name: "a", Value: []any{CtxRef{Path: []string{"none"}}}}).resolve(ctx); !ok || v.([]any)[0] != nil || !reflect.DeepEqual(miss, []string{"none"}) {
		t.Fatalf("nested unresolved: %v %v %v", v, ok, miss)
	}
}
