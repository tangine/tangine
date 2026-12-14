//ff:func feature=engine type=util control=sequence
//ff:what TestResolvedSpecs — paths and nested refs become literal values; absent paths, unresolved refs and other Backing stay
package toulmin

import (
	"reflect"
	"testing"
)

func TestResolvedSpecs(t *testing.T) {
	ctx := NewContext()
	ctx.Set("k", "v")
	other := &testSpec{Value: "s"}
	in := Backing{
		InSpec{Name: "p", Path: []string{"k"}},
		InSpec{Name: "m", Path: []string{"none"}},
		InSpec{Name: "l", Value: map[string]any{"r": CtxRef{Path: []string{"k"}}}},
		InSpec{Name: "u", Value: map[string]any{"r": CtxRef{Path: []string{"none"}}}},
		other,
	}
	want := Backing{
		InSpec{Name: "p", Value: "v"},
		InSpec{Name: "m", Path: []string{"none"}},
		InSpec{Name: "l", Value: map[string]any{"r": "v"}},
		InSpec{Name: "u", Value: map[string]any{"r": CtxRef{Path: []string{"none"}}}},
		other,
	}
	if got := resolvedSpecs(ctx, in); !reflect.DeepEqual(got, want) {
		t.Fatalf("got %#v", got)
	}
	if _, isRef := in[2].(InSpec).Value.(map[string]any)["r"].(CtxRef); !isRef {
		t.Fatal("original backing modified")
	}
}
