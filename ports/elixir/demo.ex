# Elixir on the PVM: processes, a GenServer, the standard library and its arguments.
#   bin/jam-elixir ports/elixir/demo.ex one two
defmodule Demo.Counter do
  use GenServer
  def init(count), do: {:ok, count}
  def handle_call(:get, _from, count), do: {:reply, count, count}
  def handle_cast({:add, n}, count), do: {:noreply, count + n}
end

defmodule Demo do
  def main(args) do
    IO.puts("Hello from Elixir #{System.version()}, inside the PVM. Arguments: #{inspect(args)}")

    # A process for each number; they answer in any order
    parent = self()
    for n <- 1..10, do: spawn(fn -> send(parent, {:square, n * n}) end)
    squares = for _ <- 1..10, do: receive(do: ({:square, s} -> s))
    IO.puts("10 processes sent their squares, which add up to #{Enum.sum(squares)}")

    {:ok, counter} = GenServer.start_link(Demo.Counter, 0)
    Enum.each(1..100, &GenServer.cast(counter, {:add, &1}))
    IO.puts("a GenServer counted to #{GenServer.call(counter, :get)}")

    words = "the quick brown fox jumps over the lazy dog" |> String.split() |> Enum.frequencies()
    IO.puts("#{map_size(words)} different words, \"the\" #{words["the"]} times, #{String.upcase("élan")}")
    IO.puts("2^200 = #{Integer.pow(2, 200)}")

    try do
      raise ArgumentError, "a caught error"
    rescue
      error -> IO.puts("rescued: #{Exception.message(error)}")
    end
  end
end
