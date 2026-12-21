//ff:func feature=engine type=engine control=sequence
//ff:what TestStreamLimits — no partial verdict on evidence or count overflow
package tangine

import (
	"context"
	"strings"
	"testing"
)

func TestStreamLimits(t *testing.T) {
	var ev any
	g := NewGraph("all")
	g.Rule(func(Context, Backing) (float64, any) { return 1, ev }).All("xs", "x")
	ctx := NewContext()
	count := 0
	stream := func(_ context.Context, yield func(any) error) error {
		for count < 65538 {
			count++
			if err := yield(count); err != nil {
				return err
			}
		}
		return nil
	}
	ctx.Set("xs", stream)
	if _, _, err := g.Evaluate(ctx); err == nil || !strings.Contains(err.Error(), "65536 judgments") || count != 65537 {
		t.Fatal(err, count)
	}
	count = 0
	ev = strings.Repeat("x", 1<<20)
	ctx.Set("xs", stream)
	if _, _, err := g.Evaluate(ctx); err == nil || !strings.Contains(err.Error(), "16 MiB") || count != 16 {
		t.Fatal(err, count)
	}
}
