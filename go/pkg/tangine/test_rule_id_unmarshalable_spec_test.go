//ff:type feature=engine type=model
//ff:what ruleIDUnmarshalableSpec — test helper spec whose fields cannot be JSON-marshaled
package tangine

type ruleIDUnmarshalableSpec struct {
	Fn func()
}
