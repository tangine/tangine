//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestRecursiveNetwork — a three-node cycle, overlapping feedback and a downstream self-loop
package toulmin

import (
	"math"
	"testing"
)

func TestRecursiveNetwork(t *testing.T) {
	for _, extra := range []bool{false, true} {
		calls := 0
		g := NewGraph("move")
		root := g.Rule(func(Context, Backing) (float64, any) { calls++; return 1, "move" })
		b := g.Counter(func(Context, Backing) (float64, any) { calls++; return .8, "b" })
		c := g.Counter(func(Context, Backing) (float64, any) { calls++; return .4, "c" })
		d := g.Counter(func(Context, Backing) (float64, any) { calls++; return .6, "d" })
		f := g.Counter(func(Context, Backing) (float64, any) { calls++; return 1, "f" })
		b.Attacks(c)
		c.Attacks(d)
		d.Attacks(b)
		if extra {
			c.Attacks(b, .5)
			d.Attacks(c, .25)
		}
		b.Attacks(f)
		f.Attacks(f)
		f.Attacks(root)
		ctx := NewContext()
		v, e, tr, err := g.EvaluateTrace(ctx, EvalOption{Method: Recursive})
		if err != nil || calls != 5 || len(tr) != 5 || e != "move" {
			t.Fatal(err, calls, tr)
		}
		h := map[any]float64{}
		for _, r := range tr {
			h[r.Evidence] = (r.Verdict + 1) / 2
		}
		x, y, z, w := h["b"], h["c"], h["d"], h["f"]
		k := 0.0
		if extra {
			k = 1
		}
		for _, delta := range []float64{x*(1+z+k*.5*y) - .9, y*(1+x+k*.25*z) - .7, z*(1+y) - .8, w*(1+x+w) - 1, (v+1)/2*(1+w) - 1} {
			if math.Abs(delta) > 1e-11 {
				t.Fatalf("fixed point residual %v", delta)
			}
		}
	}
}
