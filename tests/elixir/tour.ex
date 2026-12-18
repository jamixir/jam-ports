# A tour of Elixir: tests/elixir.sh runs it on the BEAM and on the PVM, and compares what they print.
# The order of keys in a map is not defined, so it is sorted where it would show.
defmodule Tour.Point do
  defstruct x: 0, y: 0
end

defmodule Tour.Shape do
  defprotocol Area do
    def area(shape)
  end
end

defmodule Tour.Square do
  defstruct side: 1
end

defimpl Tour.Shape.Area, for: Tour.Square do
  def area(%{side: side}), do: side * side
end

defmodule Tour.Oops do
  defexception message: "custom failure"
end

defmodule Tour.Counter do
  use GenServer
  def init(count), do: {:ok, count}
  def handle_call(:get, _from, count), do: {:reply, count, count}
  def handle_cast(:bump, count), do: {:noreply, count + 1}
end

defmodule Tour do
  import Bitwise

  def main(_args) do
    for {name, check} <- checks() do
      result =
        try do
          inspect(check.())
        rescue
          error -> "RAISED " <> Exception.message(error)
        catch
          kind, value -> "CAUGHT #{kind} #{inspect(value)}"
        end

      IO.puts("#{name}: #{result}")
    end

    :ok
  end

  defp checks do
    [
      {"integer_arith", fn -> {div(17, 5), rem(-17, 5), Integer.mod(-17, 5), Integer.floor_div(-17, 5), abs(-3)} end},
      {"bigint_100_factorial", fn -> Enum.reduce(1..100, 1, &*/2) |> Integer.to_string() |> String.length() end},
      {"bigint_2_pow_1000", fn -> rem(Integer.pow(2, 1000), 1_000_007) end},
      {"integer_bases", fn -> {Integer.to_string(255, 16), Integer.parse("ff", 16), Integer.digits(1234)} end},
      {"bitwise", fn -> {band(12, 10), bor(12, 10), bxor(12, 10), 1 <<< 40, -8 >>> 1} end},
      {"floats", fn -> {1.5 * 4, 10 / 4, Float.round(3.14159, 2), trunc(7.9), :math.sqrt(2.0)} end},
      {"float_to_string", fn -> {Float.to_string(0.1 + 0.2), to_string(1.0e10), "#{2.5}"} end},
      {"atoms", fn -> {:ok, String.to_atom("dynamic"), Atom.to_string(:hello), :"with space"} end},
      {"tuples", fn -> {elem({1, 2, 3}, 1), put_elem({1, 2}, 0, :a), tuple_size({}), Tuple.to_list({1, 2})} end},
      {"lists", fn -> {[1, 2] ++ [3], [1, 2, 3] -- [2], hd([9, 8]), tl([9, 8]), length([1, 2, 3]), List.flatten([1, [2, [3]]])} end},
      {"list_functions", fn -> {List.first([]), List.last([1, 2]), List.keyfind([a: 1], :a, 0), Enum.zip([[1, 2], [:a, :b]]), List.duplicate(0, 3)} end},
      {"keyword", fn -> {Keyword.get([a: 1, b: 2], :b), Keyword.put([a: 1], :c, 3), Keyword.merge([a: 1], [a: 2])} end},
      {"maps", fn -> %{a: 1} |> Map.put(:b, 2) |> Map.update!(:a, &(&1 + 10)) |> Map.delete(:x) |> Map.to_list() |> Enum.sort() end},
      {"map_functions", fn -> {Map.get(Map.new(), :k, :default), Map.fetch(%{k: 1}, :k), Map.keys(%{b: 1, a: 2}) |> Enum.sort(), Map.merge(%{a: 1}, %{a: 2}, fn _, x, y -> x + y end)} end},
      {"map_update_syntax", fn -> m = %{a: 1, b: 2}; %{m | a: 100} |> Enum.sort() end},
      {"mapset", fn -> MapSet.new([3, 1, 2, 3]) |> MapSet.put(5) |> MapSet.member?(5) end},
      {"structs", fn -> p = %Tour.Point{x: 1}; {p, %{p | y: 7}.y, Map.from_struct(p) |> Enum.sort()} end},
      {"enum_basic", fn -> {Enum.sum(1..10), Enum.max([3, 9, 2]), Enum.sort([3, 1, 2], :desc), Enum.reverse([1, 2, 3])} end},
      {"enum_more", fn -> {Enum.chunk_every(1..7, 3), Enum.zip([1, 2], [:a, :b]), Enum.with_index([:a, :b]), Enum.frequencies(~w(a b a))} end},
      {"enum_group_split", fn -> {Enum.group_by(1..6, &rem(&1, 3)), Enum.split_with(1..6, &(&1 > 3)), Enum.uniq([1, 1, 2])} end},
      {"enum_reduce_while", fn -> Enum.reduce_while(1..100, 0, fn x, acc -> if acc > 20, do: {:halt, acc}, else: {:cont, acc + x} end) end},
      {"comprehension", fn -> for x <- 1..4, y <- [:a, :b], rem(x, 2) == 0, into: %{}, do: {{x, y}, x} end},
      {"comprehension_binary", fn -> for <<byte <- "abc">>, into: "", do: <<byte + 1>> end},
      {"stream", fn -> Stream.iterate(1, &(&1 * 2)) |> Stream.map(&(&1 + 1)) |> Enum.take(5) end},
      {"range_step", fn -> {Enum.to_list(10..1//-3), Range.size(1..10//2)} end},
      {"strings", fn -> {String.upcase("héllo"), String.length("héllo"), String.reverse("abc"), String.slice("hello", 1..3)} end},
      {"string_more", fn -> {String.split("a,b,,c", ","), String.replace("aaa", "a", "b"), String.trim("  x  "), String.pad_leading("7", 3, "0")} end},
      {"string_unicode", fn -> {String.graphemes("é👍"), String.codepoints("ab"), String.valid?(<<255>>), String.downcase("ÁÉ")} end},
      {"string_contains", fn -> {String.contains?("hello", "ell"), String.starts_with?("hello", "he"), String.at("hello", -1)} end},
      {"interpolation_inspect", fn -> "list #{inspect([1, :a, "s", {1.5}])} map #{inspect(%{b: [1]})}" end},
      {"charlists", fn -> {~c"abc", to_charlist("xy"), List.to_string([104, 105])} end},
      {"sigils", fn -> {~w(one two), ~w(a b)a, ~s(quoted "here")} end},
      {"regex", fn -> Regex.run(~r/(\d+)-(\d+)/, "call 555-1234") end},
      {"binaries", fn -> <<a::16, rest::binary>> = <<1, 2, 3, 4>>; {a, rest, byte_size(rest), <<a::little-32>>} end},
      {"bitstrings", fn -> <<x::3, y::5>> = <<0b10100111>>; {x, y, bit_size(<<1::3>>)} end},
      {"base", fn -> {Base.encode16("hi"), Base.encode64("hello"), Base.decode16!("6869")} end},
      {"pattern_match", fn -> [first | _] = [1, 2]; %{key: v} = %{key: :val}; {first, v} end},
      {"case_cond_with", fn -> with {:ok, a} <- {:ok, 1}, {:ok, b} <- {:ok, 2} do a + b end end},
      {"guards", fn -> f = fn x when is_integer(x) and x > 0 -> :pos; x when is_binary(x) -> :bin; _ -> :other end; {f.(1), f.("s"), f.(-1)} end},
      {"closures_capture", fn -> add = &(&1 + &2); mul = fn a -> fn b -> a * b end end; {add.(1, 2), mul.(3).(4), Enum.map([1, 2], &Integer.to_string/1)} end},
      {"recursion_deep", fn -> count = fn _f, 0, acc -> acc; f, n, acc -> f.(f, n - 1, acc + 1) end; count.(count, 100_000, 0) end},
      {"body_recursion_deep", fn -> length(build(50_000)) end},
      {"raise_rescue", fn -> try do raise "boom" rescue e in RuntimeError -> e.message end end},
      {"custom_exception", fn -> try do raise Tour.Oops rescue e -> {e.__struct__, Exception.message(e)} end end},
      {"throw_catch", fn -> try do throw(:ball) catch :throw, value -> {:caught, value} end end},
      {"exit_catch", fn -> try do exit(:bye) catch :exit, reason -> {:exit, reason} end end},
      {"error_badarith", fn -> try do 1 + Process.get(:not_a_number, :a) rescue e -> e.__struct__ end end},
      {"after_clause", fn -> Process.put(:after, false); try do :work after Process.put(:after, true) end; Process.get(:after) end},
      {"protocol_custom_impl", fn -> Tour.Shape.Area.area(%Tour.Square{side: 3}) end},
      {"string_chars_protocol", fn -> {to_string(42), to_string(:atom), to_string([?a, ?b])} end},
      {"processes", fn -> parent = self(); pid = spawn(fn -> send(parent, {:hi, self()}) end); receive do {:hi, ^pid} -> :got after 1000 -> :timeout end end},
      {"receive_timeout", fn -> receive do :never -> :no after 10 -> :timed_out end end},
      {"links_and_trap_exit", fn -> Process.flag(:trap_exit, true); pid = spawn_link(fn -> exit(:crashed) end); receive do {:EXIT, ^pid, reason} -> reason after 1000 -> :none end end},
      {"monitor", fn -> {pid, ref} = spawn_monitor(fn -> :ok end); receive do {:DOWN, ^ref, :process, ^pid, reason} -> reason after 1000 -> :none end end},
      {"genserver", fn -> {:ok, pid} = GenServer.start_link(Tour.Counter, 41); GenServer.cast(pid, :bump); GenServer.call(pid, :get) end},
      {"agent", fn -> {:ok, agent} = Agent.start_link(fn -> [] end); Agent.update(agent, &[:x | &1]); Agent.get(agent, & &1) end},
      {"task", fn -> Task.async(fn -> 6 * 7 end) |> Task.await() end},
      {"registered_name", fn -> Process.register(self(), :tour_main); Process.whereis(:tour_main) == self() end},
      {"process_dictionary", fn -> Process.put(:k, 1); Process.get(:k) end},
      {"ets", fn -> t = :ets.new(:t, [:set]); :ets.insert(t, {:a, 1}); :ets.lookup(t, :a) end},
      {"access_get_in", fn -> data = %{a: %{b: [10, 20]}}; {get_in(data, [:a, :b]), put_in(data, [:a, :b], 0), update_in(data.a.b, &length/1)} end},
      {"erlang_modules", fn -> {:lists.seq(1, 5), :maps.from_list([{1, 2}]), :binary.split("a-b", "-"), :string.uppercase("abc")} end},
      {"term_to_binary", fn -> :erlang.binary_to_term(:erlang.term_to_binary({:a, [1, "b"]})) end},
      {"crypto_hash", fn -> :crypto.hash(:sha256, "abc") |> Base.encode16(case: :lower) end},
      {"json", fn -> if Code.ensure_loaded?(JSON), do: JSON.encode!(%{"a" => [1, true, nil]}), else: :before_elixir_1_18 end},
      {"datetime", fn -> Date.new!(2026, 12, 18) |> Date.add(30) |> Date.to_string() end},
      {"system_time", fn -> is_integer(System.monotonic_time()) end},
      {"read_a_file", fn -> File.read!("data.txt") |> String.trim() end},
      {"list_files", fn -> File.ls!(".") |> Enum.filter(&String.ends_with?(&1, ".txt")) end},
      {"write_a_file", fn -> File.write!("note.out", "kept"); File.read!("note.out") end},
      {"system_argv", fn -> System.argv() end},
      {"random_deterministic", fn -> :rand.seed(:exsss, {1, 2, 3}); is_float(:rand.uniform()) end}
    ]
  end

  defp build(0), do: []
  defp build(n), do: [n | build(n - 1)]
end
