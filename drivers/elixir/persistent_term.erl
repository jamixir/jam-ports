%% What Elixir's standard library uses of persistent_term, which AtomVM does not have.
%% Values live in a public ETS table that the first put/2 creates.
-module(persistent_term).
-export([get/1, get/2, put/2, erase/1]).

-define(TABLE, '$persistent_term').

get(Key) ->
    case lookup(Key) of
        {ok, Value} -> Value;
        error -> erlang:error(badarg, [Key])
    end.

get(Key, Default) ->
    case lookup(Key) of
        {ok, Value} -> Value;
        error -> Default
    end.

put(Key, Value) ->
    try ets:insert(?TABLE, {Key, Value})
    catch error:badarg ->
        ?TABLE = ets:new(?TABLE, [set, public, named_table]),
        ets:insert(?TABLE, {Key, Value})
    end,
    ok.

erase(Key) ->
    try ets:delete(?TABLE, Key)
    catch error:badarg -> false
    end.

lookup(Key) ->
    try ets:lookup(?TABLE, Key) of
        [{_, Value}] -> {ok, Value};
        [] -> error
    catch error:badarg -> error
    end.
