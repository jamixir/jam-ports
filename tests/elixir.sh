#!/bin/bash
# The Elixir port: its demo, a tour of the language that must print what it prints on the BEAM of this machine, and errors.
set -Eeuo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/tests
work=$(mktemp -d "$PWD/build/tests/elixir.XXXXXX")
trap 'echo "FAILED  $name (see $work)" >&2' ERR
out="$work/out"

name="Elixir's demo"
bin/jam-elixir ports/elixir/demo.ex one "two words" >"$out" 2>"$work/log" </dev/null
grep -Fq 'inside the PVM. Arguments: ["one", "two words"]' "$out"
grep -Fq '10 processes sent their squares, which add up to 385' "$out"
grep -Fq 'a GenServer counted to 5050' "$out"
grep -Fq '8 different words, "the" 2 times, ÉLAN' "$out"
grep -Fq '2^200 = 1606938044258990275541962092341162602522202993782792835301376' "$out"
grep -Fq 'rescued: a caught error' "$out"
echo "ok      $name"

name="A tour of Elixir, the same as on the BEAM"
cp tests/elixir/tour.ex tests/elixir/data.txt "$work"
(cd "$work" && elixir -e 'Code.require_file("tour.ex"); Tour.main(System.argv())' -- x) >"$work/beam" 2>/dev/null </dev/null
bin/jam-elixir --with tests/elixir/data.txt tests/elixir/tour.ex x >"$out" 2>"$work/log" </dev/null
# What AtomVM does not have: integers of more than 256 bits, Regex and :crypto. Float.round needs Elixir 1.20
gaps='^(bigint_100_factorial|bigint_2_pow_1000|regex|crypto_hash|floats): '
checks() { grep -E '^[a-z_0-9]+: ' "$1" | grep -Ev "$gaps"; }
test "$(checks "$work/beam" | wc -l)" -ge 65
diff <(checks "$work/beam") <(checks "$out")
test "$(grep -E "$gaps" "$out" | grep -c RAISED)" -ge 4
echo "ok      $name"

name="An error says what and where"
cat >"$work/fails.ex" <<'EX'
defmodule Fails do
  def main(_args) do
    IO.puts("before")
    check(%{a: 1}, :missing)
  end

  defp check(map, key), do: Map.fetch!(map, key)
end
EX
if bin/jam-elixir "$work/fails.ex" >"$out" 2>"$work/log" </dev/null; then false; fi
grep -Fxq before "$out"
grep -Fq '** (KeyError) key :missing not found' "$work/log"
grep -Fq 'fails.ex:7: Fails.check/2' "$work/log"
echo "ok      $name"

name="A program with modules in other files"
mkdir -p "$work/lib"
cat >"$work/lib/greeting.ex" <<'EX'
defmodule Greeting do
  def hello(name), do: "Hello, #{name}!"
end
EX
cat >"$work/hello.ex" <<'EX'
defmodule Hello do
  def start, do: IO.puts(Greeting.hello("JAM"))
end
EX
bin/jam-elixir --with "$work/lib" "$work/hello.ex" >"$out" 2>"$work/log" </dev/null
grep -Fxq 'Hello, JAM!' "$out"
echo "ok      $name"
