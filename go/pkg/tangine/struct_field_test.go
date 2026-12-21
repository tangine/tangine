//ff:func feature=engine type=util control=sequence
//ff:what TestStructField — exact, case-insensitive, unexported, and missing names
package tangine

import (
	"reflect"
	"testing"
)

func TestStructField(t *testing.T) {
	v := reflect.ValueOf(specHolder{UserID: "u", hidden: "h"})
	if f, ok := structField(v, "UserID"); !ok || f.String() != "u" {
		t.Fatal("exact")
	}
	if f, ok := structField(v, "userID"); !ok || f.String() != "u" {
		t.Fatal("fold")
	}
	if _, ok := structField(v, "hidden"); ok {
		t.Fatal("unexported exact")
	}
	if _, ok := structField(v, "Hidden"); ok {
		t.Fatal("unexported fold")
	}
}
