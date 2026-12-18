%% Starts the program that bin/jam-elixir names: Module.main(args) if it has main/1, otherwise Module.start().
%% The module is in JAM_MAIN, the arguments in JAM_ARGC and JAM_ARG1, JAM_ARG2...
-module(jam_elixir).
-export([start/0]).

start() ->
    Main = list_to_atom(os:getenv("JAM_MAIN")),
    Args = [unicode:characters_to_binary(os:getenv("JAM_ARG" ++ integer_to_list(N))) || N <- lists:seq(1, argc())],
    {module, Main} = code:ensure_loaded(Main),
    % Where the elixir application keeps what System.argv() returns
    elixir_config:new([{argv, Args}]),
    Parent = self(),
    % AtomVM's default heap grows a few words at a time, and then collects garbage every few allocations:
    % a list of 100,000 items took 8 s instead of 0.03 s. This one grows like the BEAM's.
    Options = [monitor, {atomvm_heap_growth, fibonacci}],
    {Pid, Ref} = spawn_opt(fun() -> Parent ! {done, self(), run(Main, Args)} end, Options),
    receive
        {done, Pid, Result} -> Result;
        {'DOWN', Ref, process, Pid, Reason} -> {failed, Reason}
    end.

argc() ->
    case os:getenv("JAM_ARGC") of
        false -> 0;
        Count -> list_to_integer(Count)
    end.

run(Main, Args) ->
    try
        case erlang:function_exported(Main, main, 1) of
            true -> Main:main(Args);
            false -> Main:start()
        end
    of
        _ -> ok
    catch
        Kind:Reason:Stacktrace ->
            % As elixir says it: ** (KeyError) key :missing not found in: %{}, and where
            Theirs = [Frame || Frame <- Stacktrace, element(1, Frame) =/= ?MODULE],
            io:put_chars(standard_error, 'Elixir.Exception':format(Kind, Reason, Theirs)),
            {failed, Reason}
    end.
