//ff:func feature=engine type=util control=sequence
//ff:what GoContext — the context.Context carried by a tangine Context, or Background
package tangine

import "context"

// GoContext returns ctx itself when the tangine Context also implements
// context.Context (a host passes its request context that way), otherwise
// context.Background(). Do functions that call context-aware APIs use it.
func GoContext(ctx Context) context.Context {
	if c, ok := ctx.(context.Context); ok {
		return c
	}
	return context.Background()
}
