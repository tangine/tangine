//ff:type feature=engine type=model
//ff:what tickContext — isolate writes and preserve host cancellation
package toulmin

import "context"

type tickContext struct {
	graph *Graph
	prior map[string]any
	context.Context
	ground Context
	local  map[string]any
}
