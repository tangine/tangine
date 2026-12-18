//ff:type feature=engine type=model
//ff:what defeatEdge — a defeat relationship between two rules in the builder
package toulmin

type defeatEdge struct {
	fromIndex, toIndex int
	from               string
	to                 string
	support            bool
	force              float64 // attack force F in [0, 1] (defeat edges only; unused by supersede edges)
}
