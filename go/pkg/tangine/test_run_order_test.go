//ff:func feature=engine type=engine control=iteration dimension=1
//ff:what TestRunOrder — RunOn firing order equals rule registration order (Active nodes only)
package tangine

import "testing"

func TestRunOrder(t *testing.T) {
	var order []string
	rec := func(name string) NodeHandler {
		return func(self TraceEntry, t Trace) error {
			// self = this handler's own node, passed directly by the engine.
			order = append(order, self.Name)
			return nil
		}
	}
	g := NewGraph("order")
	w := g.Rule(authenticate).RunOn(rec("authenticate"))
	g.Rule(WarrantA).RunOn(rec("WarrantA")).Attacks(w, 0.25)
	g.Rule(RebuttalB).RunOn(rec("RebuttalB")).Attacks(w, 0.25)

	ctx := NewContext()
	ctx.Set("authenticated", true)
	if _, _, err := g.Run(ctx); err != nil {
		t.Fatalf("run error: %v", err)
	}
	// All three rules are Active (authenticated=true, WarrantA/RebuttalB always true,
	// none attacked) → all fire in registration order.
	want := []string{"authenticate", "WarrantA", "RebuttalB"}
	if len(order) != len(want) {
		t.Fatalf("fired %d handlers, want %d: %v", len(order), len(want), order)
	}
	for i := range want {
		if order[i] != want[i] {
			t.Errorf("order[%d] = %q, want %q", i, order[i], want[i])
		}
	}
}
