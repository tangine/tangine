//ff:type feature=engine type=model
//ff:what goContextHolder — test tangine Context that is also a context.Context
package tangine

import "context"

type goContextHolder struct {
	context.Context
	*MapContext
}
