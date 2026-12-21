//ff:func feature=engine type=util control=sequence
//ff:what TestResolveSlice — ref-free slice returned as is; a slice with refs copied, original untouched
package tangine

import (
	"reflect"
	"testing"
)

func TestResolveSlice(t *testing.T) {
	ctx := NewContext()
	var miss []string
	ctx.Set("a", "A")
	plain := []any{1, 2}
	if v, changed := resolveSlice(ctx, plain, &miss); changed || &v.([]any)[0] != &plain[0] {
		t.Fatal("ref-free slice must be returned unchanged")
	}
	in := []any{1, CtxRef{Path: []string{"a"}}, 3}
	v, changed := resolveSlice(ctx, in, &miss)
	if !changed || !reflect.DeepEqual(v, []any{1, "A", 3}) {
		t.Fatalf("got %#v", v)
	}
	if _, isRef := in[1].(CtxRef); !isRef {
		t.Fatal("original slice modified")
	}
}
