// Go's runtime in a c-shared library, as gomobile makes them: each function answers what harness.c expects.
package main

import "C"

import (
	"fmt"
	"runtime"
	"runtime/debug"
	"sync"
	"time"
	"unsafe"
)

type node struct {
	pad  [512]int
	next *node
}

var none *node

//go:noinline
func deref(n *node) (ok bool) {
	defer func() {
		_, isRuntime := recover().(runtime.Error)
		ok = isRuntime
	}()
	n.next = n
	return false
}

//export GoAdd
func GoAdd() C.int { return 42 }

//export GoRoutines
func GoRoutines() C.int {
	var wg sync.WaitGroup
	var mu sync.Mutex
	sum := 0
	for i := 0; i < 100; i++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			b := make([]byte, 1<<16)
			b[i] = 1
			mu.Lock()
			sum += i
			mu.Unlock()
		}()
	}
	wg.Wait()
	runtime.GC()
	return C.int(sum)
}

type name struct{ s string }

func (n *name) String() string { return n.s }

// GoNil recovers from a nil pointer here (1), and in fmt, which prints <nil> for a nil Stringer that way (2).
//
//export GoNil
func GoNil() C.int {
	r := 0
	if deref(none) {
		r |= 1
	}
	var n *name
	if fmt.Sprint(n) == "<nil>" {
		r |= 2
	}
	return C.int(r)
}

// GoNilOften does so on many threads at once.
//
//export GoNilOften
func GoNilOften() C.int {
	var wg sync.WaitGroup
	var mu sync.Mutex
	seen := 0
	for i := 0; i < 20; i++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			for j := 0; j < 100; j++ {
				if deref(none) {
					mu.Lock()
					seen++
					mu.Unlock()
				}
				runtime.Gosched()
			}
		}()
	}
	wg.Wait()
	return C.int(seen)
}

// GoSignals: a fault at an address that is not near zero is a runtime error too, with debug.SetPanicOnFault.
//
//export GoSignals
func GoSignals() (r C.int) {
	defer debug.SetPanicOnFault(debug.SetPanicOnFault(true))
	defer func() {
		if recover() != nil {
			r = 1
		}
	}()
	return C.int(*(*int32)(unsafe.Pointer(far)))
}

var far = uintptr(0x7000_0000) // macOS maps nothing below 4 GB

// GoClock: the time is read without a system call (bionic_vdso), which is a signal: 1 when 100000 readings
// take under 0.2 s, 2 when it goes forward as a sleep does, 4 when the date is a date.
//
//export GoClock
func GoClock() C.int {
	r := 0
	start := time.Now()
	for i := 0; i < 100000; i++ {
		time.Now()
	}
	if time.Since(start) < 200*time.Millisecond {
		r |= 1
	}
	start = time.Now()
	time.Sleep(20 * time.Millisecond)
	if d := time.Since(start); d >= 20*time.Millisecond && d < 2*time.Second {
		r |= 2
	}
	if y := start.Year(); y >= 2024 && y < 2100 {
		r |= 4
	}
	return C.int(r)
}

func main() {}
