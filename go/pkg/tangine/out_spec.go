//ff:type feature=engine type=model
//ff:what OutSpec — a do output: a name bound to the ctx path (1–2 steps) it is written to
package tangine

// OutSpec tells a do where to write one named output. Generated code writes
// e.g. tangine.OutSpec{Name: "total", Path: []string{"total"}}.
type OutSpec struct {
	Name string
	Path []string
}
