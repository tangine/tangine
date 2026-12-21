package toulmin

import (
	"errors"
	"testing"
)

func TestTick(t *testing.T) {
	read := func(c Context, k string) float64 {
		v, _ := readRef(c, []string{"judgments", k, "verdict"})
		return v.(float64)
	}
	makeGraph := func(name, src string, add float64) *Graph {
		g := NewGraph(name)
		g.Rule(func(c Context, _ Backing) (float64, any) { return read(c, src) + add, name })
		return g
	}
	a, b := makeGraph("a", "b", .25), makeGraph("b", "a", .5)
	stop, other := makeGraph("stop", "a", 0), makeGraph("other", "stop", 0)
	for _, gs := range [][]*Graph{{a, b}, {b, a}} {
		c := NewContext()
		for i, want := range [][4]float64{{.25, .5, .25, 0}, {.75, .75, .75, .25}} {
			result, err := Tick(c, gs, []*Graph{stop, other}, map[string]EvalOption{"stop": {Trace: true}})
			if err != nil {
				t.Fatal(err)
			}
			got := [4]float64{read(c, "a"), read(c, "b"), result["stop"].Verdict, result["other"].Verdict}
			if got != want || result["stop"].Evidence != "stop" || len(result["stop"].Trace) == 0 {
				t.Fatalf("round %d: %v %v", i, got, result)
			}
		}
	}
}

func TestTickFailure(t *testing.T) {
	c := NewContext()
	a := NewGraph("a")
	a.Rule(func(c Context, _ Backing) (float64, any) { c.Set("leak", 1); return 1, nil })
	for _, stops := range [][]*Graph{nil, {nil}, {a}, {NewGraph("broken")}} {
		if _, err := Tick(c, []*Graph{a}, stops, nil); err == nil {
			t.Fatal("accepted invalid tick")
		}
		if _, ok := c.Get("judgments"); ok {
			t.Fatal("partial judgments")
		}
		if _, ok := c.Get("leak"); ok {
			t.Fatal("leaked writes")
		}
	}
}

func TestTickWithAction(t *testing.T) {
	for _, fail := range []bool{false, true} {
		ctx := NewContext()
		g, stop := NewGraph("move"), NewGraph("done")
		g.Rule(func(Context, Backing) (float64, any) { return .75, nil })
		calls := 0
		stop.Rule(func(c Context, _ Backing) (float64, any) {
			calls++
			ack, _ := c.Get("ack")
			if ack == true {
				return 1, nil
			}
			return -1, nil
		})
		errAction := errors.New("action failed")
		result, err := TickWithAction(ctx, []*Graph{g}, []*Graph{stop}, nil, func(c Context) error {
			v, _ := readRef(c, []string{"judgments", "move", "verdict"})
			if v != .75 {
				t.Fatal(v)
			}
			if _, ok := ctx.Get("judgments"); ok {
				t.Fatal("published before stop")
			}
			c.Set("ack", true)
			if fail {
				return errAction
			}
			return nil
		})
		if fail {
			if err != errAction || calls != 0 {
				t.Fatal(err, calls)
			}
			if _, ok := ctx.Get("judgments"); ok {
				t.Fatal("published failed tick")
			}
		} else if err != nil || calls != 1 || result["done"].Verdict != 1 {
			t.Fatal(err, result, calls)
		}
	}
}
