//ff:type feature=engine type=model
//ff:what tickContext — isolate writes and preserve host cancellation
package tangine

import "context"

type tickContext struct {
	context.Context
	ground Context
	local  map[string]any
}
