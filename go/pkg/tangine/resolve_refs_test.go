//ff:func feature=engine type=util control=sequence
//ff:what TestResolveRefs — top-level ref, absent ref → nil and listed, nested map/slice refs, and ref-free values unchanged
package tangine

import (
	"reflect"
	"testing"
)

func TestResolveRefs(t *testing.T) {
	ctx := NewContext()
	ctx.Set("user", map[string]any{"id": int64(7)})
	var miss []string
	if v, changed := resolveRefs(ctx, CtxRef{Path: []string{"user", "id"}}, &miss); !changed || v != int64(7) {
		t.Fatalf("top ref: %v %v", v, changed)
	}
	if v, changed := resolveRefs(ctx, CtxRef{Path: []string{"none"}}, &miss); !changed || v != nil || len(miss) != 1 || miss[0] != "none" {
		t.Fatalf("absent ref: %v %v", v, changed)
	}
	in := map[string]any{"opts": map[string]any{"user-id": CtxRef{Path: []string{"user", "id"}}}, "list": []any{1, CtxRef{Path: []string{"user", "id"}}}}
	v, changed := resolveRefs(ctx, in, &miss)
	want := map[string]any{"opts": map[string]any{"user-id": int64(7)}, "list": []any{1, int64(7)}}
	if !changed || !reflect.DeepEqual(v, want) || len(miss) != 1 {
		t.Fatalf("nested: %#v", v)
	}
	if _, isRef := in["opts"].(map[string]any)["user-id"].(CtxRef); !isRef {
		t.Fatal("original value modified")
	}
	if v, changed := resolveRefs(ctx, "money", &miss); changed || v != "money" {
		t.Fatal("plain value")
	}
}
