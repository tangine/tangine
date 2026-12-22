package tangine

import (
	"context"
	"errors"
	"testing"
)

func TestHostCancellation(t *testing.T) {
	for _, trace := range []bool{false, true} {
		parent, cancel := context.WithCancel(context.Background())
		ctx := &itemContext{parent, NewContext(), NewContext()}
		g := NewGraph("claim")
		root := g.Rule(func(Context, Backing) (float64, any) { cancel(); return 1, nil })
		called := false
		g.Counter(func(Context, Backing) (float64, any) { called = true; return 1, nil }).Attacks(root)
		_, _, err := g.Evaluate(ctx, EvalOption{Trace: trace})
		if !errors.Is(err, context.Canceled) || called {
			t.Fatalf("trace=%v err=%v called=%v", trace, err, called)
		}
		if _, ok := ctx.Get("judgments"); ok {
			t.Fatal("published canceled claim")
		}
	}
	parent, cancel := context.WithCancel(context.Background())
	defer cancel()
	ctx := &itemContext{parent, NewContext(), NewContext()}
	a := NewGraph("a")
	a.Rule(func(Context, Backing) (float64, any) { return 1, nil })
	stop := NewGraph("stop")
	called := false
	stop.Rule(func(Context, Backing) (float64, any) { called = true; return 1, nil })
	_, err := TickWithAction(ctx, []*Graph{a}, []*Graph{stop}, nil, func(c Context) error { c.Set("done", true); cancel(); return nil })
	if !errors.Is(err, context.Canceled) || called {
		t.Fatalf("err=%v called=%v", err, called)
	}
	if _, ok := ctx.Get("judgments"); ok {
		t.Fatal("published canceled tick")
	}
	if v, _ := ctx.Get("done"); v != true {
		t.Fatal("lost action write")
	}
}
