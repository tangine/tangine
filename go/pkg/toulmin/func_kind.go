//ff:type feature=engine type=model
//ff:what FuncKind — the shape of a registered function (rule or do)
package toulmin

// FuncKind classifies a function by its signature.
type FuncKind int

const (
	// KindInvalid is any signature that is neither a rule nor a do.
	KindInvalid FuncKind = iota
	// KindRule is func(Context, Backing) (float64, any). The deprecated
	// (bool, any) form is also KindRule until the next cleanup removes it.
	KindRule
	// KindDo is func(Context, Backing) error (do and undo alike).
	KindDo
)
