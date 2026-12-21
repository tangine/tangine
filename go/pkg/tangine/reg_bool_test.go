//ff:func feature=engine type=rule control=sequence
//ff:what RegBool — test bool-form rule registered in sample Registries
package tangine

func RegBool(ctx Context, backing Backing) (bool, any) { return true, nil }
