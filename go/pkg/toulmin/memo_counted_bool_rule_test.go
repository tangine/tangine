//ff:func feature=engine type=rule control=sequence
//ff:what MemoCountedBoolRule — named bool-form test rule that counts its runs
package toulmin

// MemoCountedBoolRule counts each run in memoCalls and returns true.
func MemoCountedBoolRule(ctx Context, backing Backing) (bool, any) {
	memoCalls.Add(1)
	return true, "bool"
}
