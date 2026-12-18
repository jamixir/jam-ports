%% Added to AtomVM's module erlang.

%% erlang:fun_info_mfa/1 of OTP, which Task uses.
fun_info_mfa(Fun) ->
    {module, Module} = erlang:fun_info(Fun, module),
    {name, Name} = erlang:fun_info(Fun, name),
    {arity, Arity} = erlang:fun_info(Fun, arity),
    {Module, Name, Arity}.
