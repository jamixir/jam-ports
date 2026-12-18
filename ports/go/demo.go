// Go on the PVM: goroutines, channels, maps, files, a timer and its arguments.
//
//	bin/jam-go ports/go/demo.go one two
package main

import (
	"fmt"
	"os"
	"sort"
	"strings"
	"sync"
	"time"
)

func main() {
	fmt.Println("Hello from Go, inside the PVM. Arguments:", os.Args[1:])

	// A goroutine for each number; the channel gathers what they send
	squares := make(chan int)
	var wait sync.WaitGroup
	for n := 1; n <= 10; n++ {
		wait.Add(1)
		go func() { defer wait.Done(); squares <- n * n }()
	}
	go func() { wait.Wait(); close(squares) }()
	sum := 0
	for square := range squares {
		sum += square
	}
	fmt.Println("10 goroutines sent their squares, which add up to", sum)

	counts := map[string]int{}
	for _, word := range strings.Fields("the quick brown fox jumps over the lazy dog and the dog sleeps") {
		counts[word]++
	}
	words := make([]string, 0, len(counts))
	for word := range counts {
		words = append(words, word)
	}
	sort.Strings(words)
	fmt.Printf("%d different words, \"the\" %d times, first %q\n", len(words), counts["the"], words[0])

	if err := os.WriteFile("note.txt", []byte("written by Go, inside the PVM"), 0o644); err != nil {
		fmt.Println("cannot write:", err)
		os.Exit(1)
	}
	note, err := os.ReadFile("note.txt")
	if err != nil {
		fmt.Println("cannot read:", err)
		os.Exit(1)
	}
	fmt.Println("the file says:", string(note))

	start := time.Now()
	time.Sleep(250 * time.Millisecond)
	fmt.Println("slept", time.Since(start).Round(time.Millisecond))
}
