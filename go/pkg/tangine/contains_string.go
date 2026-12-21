//ff:func feature=engine type=util control=iteration dimension=1
//ff:what containsString — reports whether list contains s
package tangine

// containsString reports whether list contains s.
func containsString(list []string, s string) bool {
	for _, v := range list {
		if v == s {
			return true
		}
	}
	return false
}
