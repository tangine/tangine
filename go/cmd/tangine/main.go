//ff:func feature=cli type=command control=sequence
//ff:what main — tangine CLI entrypoint
package main

import (
	"fmt"
	"os"

	"github.com/tangine/tangine/go/internal/cli"
)

func main() {
	if err := cli.NewRootCmd().Execute(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
