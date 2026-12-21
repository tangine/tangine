//ff:func feature=engine type=util control=sequence
//ff:what TestGoContext — a Context that is a context.Context is returned; otherwise Background
package tangine

import (
	"context"
	"testing"
)

func TestGoContext(t *testing.T) {
	base := context.WithValue(context.Background(), goContextKey{}, "v")
	h := goContextHolder{Context: base, MapContext: NewContext()}
	if GoContext(h).Value(goContextKey{}) != "v" {
		t.Fatal("embedded context not returned")
	}
	if GoContext(NewContext()) != context.Background() {
		t.Fatal("want Background")
	}
}
