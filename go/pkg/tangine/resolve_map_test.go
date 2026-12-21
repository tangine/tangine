//ff:func feature=engine type=util control=sequence
//ff:what TestResolveMap — ref-free map returned as is; a map with refs copied with the rest kept
package tangine

import (
	"reflect"
	"testing"
)

func TestResolveMap(t *testing.T) {
	ctx := NewContext()
	var miss []string
	ctx.Set("a", "A")
	plain := map[string]any{"x": 1}
	if v, changed := resolveMap(ctx, plain, &miss); changed || reflect.ValueOf(v).Pointer() != reflect.ValueOf(plain).Pointer() {
		t.Fatal("ref-free map must be returned unchanged")
	}
	v, changed := resolveMap(ctx, map[string]any{"x": 1, "r": CtxRef{Path: []string{"a"}}, "y": "y"}, &miss)
	if !changed || !reflect.DeepEqual(v, map[string]any{"x": 1, "r": "A", "y": "y"}) {
		t.Fatalf("got %#v", v)
	}
}
