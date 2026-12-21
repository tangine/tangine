//ff:type feature=engine type=model
//ff:what CtxRef — a ctx reference placed anywhere inside an InSpec literal, resolved at read time
package tangine

// CtxRef marks a Context reference inside an InSpec Value — at the top or
// nested in map[string]any / []any values at any depth. Backing.Get (and so
// Arg, OptArg) replaces each CtxRef with the value at Path in the current
// Context when it reads the input; the InSpec's own Value is never modified.
// Path walks like an InSpec path: the first step is a ctx key, later steps a
// map key or exported struct field. Generated code writes e.g.
//
//	tangine.InSpec{Name: "opts", Value: map[string]any{
//		"user-id": tangine.CtxRef{Path: []string{"user", "id"}},
//	}}
//
// An absent reference is an error for Arg; Backing.Get and OptArg treat a
// top-level one as an absent input and a nested one as nil.
type CtxRef struct {
	Path []string
}
