// A tour of Go: tests/go.sh runs it on this machine and on the PVM, and compares what they print.
package main

import (
	"bufio"
	"bytes"
	"crypto/sha256"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"math"
	"math/big"
	"math/rand"
	"os"
	"regexp"
	"slices"
	"sort"
	"strconv"
	"strings"
	"sync"
	"time"
	"unicode"
	"unicode/utf8"
)

type Shape interface{ Area() float64 }

type Square struct{ Side float64 }

func (s Square) Area() float64 { return s.Side * s.Side }

type Circle struct{ Radius float64 }

func (c Circle) Area() float64 { return math.Pi * c.Radius * c.Radius }

type Point struct {
	X, Y int
	Name string `json:"name,omitempty"`
}

func Map[T, U any](items []T, f func(T) U) []U {
	out := make([]U, 0, len(items))
	for _, item := range items {
		out = append(out, f(item))
	}
	return out
}

var errNotFound = errors.New("not found")

func find(key string) error { return fmt.Errorf("find %q: %w", key, errNotFound) }

func recovered() (message string) {
	defer func() { message = fmt.Sprint("recovered: ", recover()) }()
	var items []int
	_ = items[3]
	return "no panic"
}

func fib(n int) int {
	if n < 2 {
		return n
	}
	return fib(n-1) + fib(n-2)
}

func main() {
	check := func(name string, value any) { fmt.Printf("%s: %v\n", name, value) }

	check("integers", fmt.Sprint(17/5, -17%5, int64(1)<<40, ^0, int64(math.MaxInt64)))
	check("floats", fmt.Sprintf("%.4f %g %v %v", math.Sqrt(2), 1e21, 0.1+0.2, math.Inf(1)))
	check("big_ints", new(big.Int).Exp(big.NewInt(2), big.NewInt(200), nil).String())
	check("strconv", fmt.Sprint(strconv.Itoa(-42), strconv.Quote("tab\t"), strconv.FormatInt(255, 16)))
	parsed, err := strconv.Atoi("12x")
	check("strconv_error", fmt.Sprint(parsed, err))
	check("strings", strings.Join([]string{strings.ToUpper("élan"), strings.Repeat("ab", 3), strings.TrimSpace("  x ")}, ","))
	check("string_fields", strings.Fields(" the quick  brown fox "))
	check("runes", fmt.Sprint(utf8.RuneCountInString("héllo👍"), unicode.IsUpper('É'), []rune("añ")))
	check("bytes", string(bytes.ToUpper([]byte("bytes"))))
	check("slices", fmt.Sprint(slices.Max([]int{3, 9, 2}), slices.Index([]string{"a", "b"}, "b"), slices.Contains([]int{1, 2}, 3)))
	numbers := []int{5, 2, 8, 1, 9}
	sort.Ints(numbers)
	check("sort", numbers)
	people := []Point{{3, 1, "c"}, {1, 2, "a"}, {2, 3, "b"}}
	sort.Slice(people, func(i, j int) bool { return people[i].X < people[j].X })
	check("sort_slice", people)
	counts := map[string]int{}
	for _, word := range strings.Fields("a b a c b a") {
		counts[word]++
	}
	keys := make([]string, 0, len(counts))
	for key := range counts {
		keys = append(keys, key)
	}
	sort.Strings(keys)
	check("maps", fmt.Sprint(keys, counts["a"], len(counts)))
	check("generics", Map([]int{1, 2, 3}, func(n int) string { return strconv.Itoa(n * n) }))
	shapes := []Shape{Square{2}, Circle{1}}
	total := 0.0
	for _, shape := range shapes {
		total += shape.Area()
	}
	check("interfaces", fmt.Sprintf("%.3f", total))
	var shape Shape = Circle{2}
	_, isSquare := shape.(Square)
	check("type_assertion", isSquare)
	check("errors", fmt.Sprint(find("k"), errors.Is(find("k"), errNotFound)))
	check("recover", recovered())
	add := func(a int) func(int) int { return func(b int) int { return a + b } }
	check("closures", add(3)(4))
	order := []string{}
	func() {
		defer func() { order = append(order, "first") }()
		defer func() { order = append(order, "second") }()
	}()
	check("defer", order)
	results := make(chan int, 10)
	var wait sync.WaitGroup
	for n := 1; n <= 10; n++ {
		wait.Add(1)
		go func() { defer wait.Done(); results <- n * n }()
	}
	wait.Wait()
	close(results)
	sum := 0
	for value := range results {
		sum += value
	}
	check("goroutines", sum)
	var mutex sync.Mutex
	counter := 0
	var group sync.WaitGroup
	for i := 0; i < 50; i++ {
		group.Add(1)
		go func() { defer group.Done(); mutex.Lock(); counter++; mutex.Unlock() }()
	}
	group.Wait()
	check("mutex", counter)
	timeout := time.After(50 * time.Millisecond)
	never := make(chan int)
	select {
	case <-never:
		check("select", "never")
	case <-timeout:
		check("select", "timed out")
	}
	encoded, _ := json.Marshal(map[string]any{"b": []int{1, 2}, "a": Point{1, 2, ""}})
	check("json_encode", string(encoded))
	var decoded Point
	err = json.Unmarshal([]byte(`{"X": 7, "Y": 8, "name": "p"}`), &decoded)
	check("json_decode", fmt.Sprint(decoded, err))
	check("regexp", regexp.MustCompile(`(\d+)-(\d+)`).FindStringSubmatch("call 555-1234"))
	digest := sha256.Sum256([]byte("abc"))
	check("sha256", hex.EncodeToString(digest[:]))
	check("base64", base64.StdEncoding.EncodeToString([]byte("hello")))
	random := rand.New(rand.NewSource(42))
	check("seeded_random", fmt.Sprint(random.Intn(1000), random.Intn(1000)))
	scanner := bufio.NewScanner(strings.NewReader("one\ntwo\nthree"))
	lines := 0
	for scanner.Scan() {
		lines++
	}
	check("bufio", lines)
	check("time_format", time.Date(2026, 12, 18, 9, 5, 0, 0, time.UTC).Add(36*time.Hour).Format(time.RFC3339))
	check("duration", (90 * time.Minute).String())
	data, err := os.ReadFile("data.txt")
	check("read_file", fmt.Sprint(strings.TrimSpace(string(data)), err))
	err = os.WriteFile("out.txt", []byte("kept"), 0o644)
	written, _ := os.ReadFile("out.txt")
	check("write_file", fmt.Sprint(string(written), err))
	entries, err := os.ReadDir(".")
	names := []string{}
	for _, entry := range entries {
		if strings.HasSuffix(entry.Name(), ".txt") {
			names = append(names, entry.Name())
		}
	}
	sort.Strings(names)
	check("read_dir", fmt.Sprint(names, err))
	_, err = os.Stat("missing.txt")
	check("missing_file", errors.Is(err, os.ErrNotExist))
	check("args", os.Args[1:])
	check("fib", fib(20))
}
