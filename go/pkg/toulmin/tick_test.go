package toulmin

import "testing"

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
