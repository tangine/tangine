//ff:type feature=engine type=model
//ff:what itemContext — isolated local bindings with read access to the enclosing context
package tangine

import "context"

type itemContext struct {
	context.Context
	*MapContext
	parent interface{ Get(string) (any, bool) }
}
