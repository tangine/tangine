//ff:type feature=engine type=interface
//ff:what memoHolder — a Context that carries a rule result memo (MapContext, or a type embedding it)
package tangine

// memoHolder is implemented by *MapContext and by any Context type that
// embeds it; the engine memoizes rule results only for such contexts.
type memoHolder interface {
	memoStore() *ruleMemo
}
