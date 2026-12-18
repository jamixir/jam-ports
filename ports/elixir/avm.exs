# Makes the .avm files that AtomVM loads, with the Erlang and Elixir of this machine.
#
#   elixir avm.exs stdlib ATOMVM_SOURCE OUT.avm   the standard library: Elixir's own modules, some of OTP's,
#                                                 and AtomVM's Erlang modules with the additions of drivers/elixir
#   elixir avm.exs program OUT.avm LAUNCHER.beam FILE.ex [MORE.ex...]
#                                                 compiles a program and prints the module that it starts with:
#                                                 the first one of FILE.ex with main/1, or else with start/0
#
# The format is AtomVM's doc/src/packbeam-format.md.
defmodule Avm do
  # The chunks that AtomVM reads. LocT names the functions in an error's stacktrace: without it AtomVM crashes there
  @chunks ~w(AtU8 Code ExpT LocT ImpT LitT LitU FunT StrT Type Line)c

  # From OTP: what Elixir uses and AtomVM does not have. string replaces AtomVM's, that has less of it
  @otp ~w(unicode_util rand string)a

  def main(["stdlib", source, out]), do: stdlib(source, out)
  def main(["program", out, launcher, main | more]), do: program(out, launcher, main, more)

  def main(_) do
    IO.puts(:stderr, "usage: elixir avm.exs stdlib ATOMVM_SOURCE OUT.avm | program OUT.avm LAUNCHER.beam FILE.ex...")
    System.halt(2)
  end

  defp stdlib(source, out) do
    work = Path.join(Path.dirname(out), "stdlib-beams")
    File.rm_rf!(work)
    File.mkdir_p!(work)
    lib = Path.expand("../../drivers/elixir", __DIR__)
    includes = [Path.join(source, "libs/include"), Path.join(source, "libs")]

    atomvm =
      for dir <- ~w(estdlib eavmlib), file <- Path.wildcard(Path.join([source, "libs", dir, "src", "*.erl"])) do
        addition = Path.join([lib, "additions", Path.basename(file)])
        file = if File.exists?(addition), do: extend(file, addition, work), else: file
        compile(file, work, [Path.dirname(file), Path.join([source, "libs", dir, "include"]) | includes])
      end

    ours = for file <- Path.wildcard(Path.join(lib, "*.erl")), do: compile(file, work, includes)
    otp = for module <- @otp, do: :code.which(module) |> List.to_string()
    elixir = Path.wildcard(Path.join(:code.lib_dir(:elixir), "ebin/*.beam"))

    # The first file with a module's name is the one that counts
    files = Enum.uniq_by(ours ++ otp ++ elixir ++ atomvm, &Path.basename/1)
    write(out, Enum.map(files, &section(&1, 2)))
  end

  defp program(out, launcher, main, more) do
    beams = Path.join(Path.dirname(out), "beams")
    File.rm_rf!(beams)
    File.mkdir_p!(beams)

    case Kernel.ParallelCompiler.compile_to_path([main | more], beams, return_diagnostics: true) do
      {:ok, modules, _} ->
        source = Path.expand(main)
        own = Enum.filter(modules, &(List.to_string(&1.module_info(:compile)[:source]) == source))
        entry = Enum.find(own, &function_exported?(&1, :main, 1)) || Enum.find(own, &function_exported?(&1, :start, 0))
        if !entry, do: raise("#{main} has no module with main/1 or start/0")
        pack(out, [launcher | Path.wildcard(Path.join(beams, "*.beam"))])
        IO.puts(entry)

      {:error, _, _} ->
        System.halt(1)
    end
  end

  # AtomVM's module, with the functions of the addition at its end and in its exports
  defp extend(file, addition, work) do
    text = File.read!(addition)
    exports = Regex.scan(~r/^([a-z_]+)\(([^)]*)\)\s*->/m, text) |> Enum.map(fn [_, name, args] -> "#{name}/#{arity(args)}" end)
    source = File.read!(file) |> String.replace("-export([", "-export([#{exports |> Enum.uniq() |> Enum.join(", ")}, ", global: false)
    path = Path.join(work, Path.basename(file))
    File.write!(path, source <> "\n" <> text)
    path
  end

  defp arity(""), do: 0
  defp arity(args), do: args |> String.split(",") |> length()

  defp compile(file, outdir, includes) do
    # deterministic: the modules keep the names of their files, not the paths of this machine
    options = [:report_errors, :deterministic, outdir: String.to_charlist(outdir)] ++ Enum.map(includes, &{:i, String.to_charlist(&1)})

    case :compile.file(String.to_charlist(file), options) do
      {:ok, module} -> Path.join(outdir, "#{module}.beam")
      _ -> raise "#{file} does not compile"
    end
  end

  # Flags: 2 is a BEAM file, 1 the one with start/0 that AtomVM runs
  defp pack(out, [first | rest]), do: write(out, [section(first, 3) | Enum.map(rest, &section(&1, 2))])

  defp write(out, sections), do: File.write!(out, ["#!/usr/bin/env AtomVM\n", <<0, 0>>, sections, header(0, 0, "end")])

  defp section(file, flags) do
    {:ok, module, chunks} = :beam_lib.all_chunks(String.to_charlist(file))

    chunks =
      for {id, data} <- chunks, id in @chunks do
        case {id, data} do
          # AtomVM has no zlib: the literals go uncompressed
          {~c"LitT", <<size::32, compressed::binary>>} when size > 0 -> {~c"LitU", :zlib.uncompress(compressed)}
          chunk -> chunk
        end
      end

    {:ok, beam} = :beam_lib.build_module(chunks)
    name = "#{module}.beam"
    head = pad(header(0, flags, name))
    size = byte_size(head) + byte_size(pad(beam))
    [pad(header(size, flags, name)), pad(beam)]
  end

  defp header(size, flags, name), do: <<size::32, flags::32, 0::32, name::binary, 0>>

  defp pad(data) do
    case rem(byte_size(data), 4) do
      0 -> data
      rest -> data <> :binary.copy(<<0>>, 4 - rest)
    end
  end
end

Avm.main(System.argv())
