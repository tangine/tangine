package toulmin

import (
	"math"
	"testing"
)

func TestCompoundRates(t *testing.T) {
	for _, tc := range []struct {
		grow     bool
		bound    []float64
		recovery float64
		want     []float64
	}{
		{false, nil, 0, []float64{.5, .4, .32, .256}},
		{false, nil, .1, []float64{.5, .4, .33, .281}},
		{false, []float64{.35}, 0, []float64{.5, .4, .35, .35}},
		{true, nil, 0, []float64{.5, .6, .72, .864, 1.0368, 1.24416, 1.492992, 1.7915904, 2, 2}},
		{true, []float64{.7}, 0, []float64{.5, .6, .7, .7}},
	} {
		g := NewGraph("g")
		root := g.Rule(func(Context, Backing) (float64, any) { return 0, nil })
		in := g.Rule(func(Context, Backing) (float64, any) { return 1, nil })
		in.Supports(root, .5)
		if tc.grow {
			in.Strengthen(root, .2, tc.recovery, tc.bound...)
		} else {
			in.Weaken(root, .2, tc.recovery, tc.bound...)
		}
		stop := NewGraph("stop")
		stop.Rule(func(Context, Backing) (float64, any) { return 1, nil })
		for _, trace := range []bool{false, true} {
			c := NewContext()
			prev := 0.
			for i, w := range tc.want {
				_, e := Tick(c, []*Graph{g}, []*Graph{stop}, map[string]EvalOption{"g": {Trace: trace, Retention: .6}})
				if e != nil {
					t.Fatal(e)
				}
				raw, _ := c.Get("judgments")
				r := raw.(map[string]any)["g"].(map[string]any)["results"].([]EvalResult)[0]
				prev = .6*prev + .4*w/(1+w)
				if math.Abs(r.Verdict-prev) > 1e-12 {
					t.Fatal(i, r.Verdict, prev)
				}
				if trace && (r.TickTrace == nil || len(r.TickTrace.Edges) != 1 || math.Abs(r.TickTrace.Edges[0].Current-w) > 1e-12) {
					t.Fatal(r.TickTrace)
				}
			}
			v, _, e := g.Evaluate(NewContext())
			if e != nil || math.Abs(v-1./3) > 1e-12 {
				t.Fatal(v, e)
			}
		}
	}
}
func TestTickFailureAndRecovery(t *testing.T) {
	g := NewGraph("g")
	root := g.Rule(func(Context, Backing) (float64, any) { return 0, nil })
	x := 1.
	in := g.Counter(func(Context, Backing) (float64, any) { return x, nil })
	in.Attacks(root, .5)
	in.Weaken(root, 1, .5)
	stop := NewGraph("s")
	stop.Rule(func(Context, Backing) (float64, any) { return 0, nil })
	c := NewContext()
	step := func(opt EvalOption) error {
		_, e := Tick(c, []*Graph{g}, []*Graph{stop}, map[string]EvalOption{"s": opt})
		return e
	}
	if step(EvalOption{Retention: 1.2}) == nil {
		t.Fatal("bad retention")
	}
	for _, tc := range [][2]float64{{1, -1. / 3}, {1, 0}, {0, 0}, {1, -.375 / 1.375}} {
		x = tc[0]
		if err := step(EvalOption{}); err != nil {
			t.Fatal(err)
		}
		v, _ := readRef(c, []string{"judgments", "g", "verdict"})
		if math.Abs(v.(float64)-tc[1]) > 1e-12 {
			t.Fatal(v, tc)
		}
	}
}
