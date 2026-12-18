//ff:type feature=engine type=engine
//ff:what Graph — defeats graph with rule registration and evaluation
package toulmin

import "sync/atomic"

// Graph accumulates rules and defeat edges for graph construction and evaluation.
type Graph struct {
	adaptive    bool
	wiringErr   error
	name        string
	rules       []RuleMeta
	roleByIndex []string
	roles       map[string]string
	defeats     []defeatEdge
	supersedes  []defeatEdge
	compiled    atomic.Pointer[evalPlan]
}
