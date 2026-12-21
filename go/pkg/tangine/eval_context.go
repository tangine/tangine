//ff:type feature=engine type=engine
//ff:what evalContext — shared state for lazy graph evaluation
package tangine

// evalContext holds the shared state for shunting lazy evaluation.
type evalContext struct {
	alpha, exponent float64
	cycles          map[string]*rebuttalComponent
	fnMap           map[string]func(Context, Backing) (float64, any)
	memoKeys        map[string]uintptr // rule id → memo key of its registered function (0 = no memo)
	qualMap         map[string]float64
	strMap          map[string]Strength
	backingMap      map[string]Backing
	edges           map[string][]string
	attackerSet     map[string]bool
	ran             map[string]bool
	active          map[string]bool    // derived: ruleVerdict > -1
	ruleVerdict     map[string]float64 // rule function's own return value v in [-1, 1]
	applicability   map[string]float64 // a_eff includes support and exception gates
	supports        map[string][]bool
	hasSupport      map[string]bool
	forces          map[string][]float64 // forces[to][i] is the force of edges[to][i]; missing → 1
	evidence        map[string]any
	trace           []TraceEntry
	roleMap         map[string]string
	err             error
	verdictCache    map[string]float64
	supersedeBy     map[string][]string
	levelMap        map[string]Level
	levelSetMap     map[string]bool
	home            *evalPlan // the plan whose shared maps this state uses
}
