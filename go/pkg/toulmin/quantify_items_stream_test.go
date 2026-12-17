//ff:func feature=engine type=engine control=sequence
//ff:what TestStreamQuantifiers — compare stream and list verdicts, delayed errors and evidence
package toulmin

import (
	"context"
	"errors"
	"reflect"
	"strings"
	"testing"
)

func TestStreamQuantifiers(t *testing.T) {
	score := func(c Context, b Backing) (float64, any) { v, _ := c.Get("x"); return v.(float64), v }
	all, anyGraph := NewGraph("all"), NewGraph("any")
	all.Rule(score).All("xs", "x")
	anyGraph.Rule(score).Any("xs", "x")
	ctx := NewContext()
	var rows []float64
	var sourceErr error
	stream := func(_ context.Context, yield func(any) error) error {
		for _, v := range rows {
			if err := yield(v); err != nil {
				return err
			}
		}
		return sourceErr
	}
	compare := func(g *Graph) {
		t.Helper()
		ctx.Set("xs", rows)
		_, want, err := g.evaluateRows(ctx, EvalOption{Trace: true})
		if err != nil {
			t.Fatal(err)
		}
		ctx.Set("xs", stream)
		_, got, err := g.evaluateRows(ctx, EvalOption{Trace: true})
		if err != nil || !reflect.DeepEqual(got, want) {
			t.Fatalf("got %+v %v want %+v", got, err, want)
		}
	}
	compare(all)
	compare(anyGraph)
	rows = []float64{.3, .7, .6}
	compare(all)
	compare(anyGraph)
	rows = []float64{-1, 1, .5}
	compare(all)
	compare(anyGraph)
	rows = append(rows, 2)
	ctx.Set("xs", stream)
	if _, _, err := anyGraph.Evaluate(ctx); err == nil || !strings.Contains(err.Error(), "xs[3]") {
		t.Fatal(err)
	}
	rows = rows[:3]
	sourceErr = errors.New("read failure")
	ctx.Set("xs", stream)
	if _, _, err := all.Evaluate(ctx); err == nil || !strings.Contains(err.Error(), "read failure") {
		t.Fatal(err)
	}
}
