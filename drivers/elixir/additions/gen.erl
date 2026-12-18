%% Added to AtomVM's module gen.

%% What Elixir's GenServer and Agent call to start a server: gen:start/5,6 of OTP.
start(gen_server, link, Module, Args, Options) -> gen_server:start_link(Module, Args, Options);
start(gen_server, monitor, Module, Args, Options) -> gen_server:start_monitor(Module, Args, Options);
start(gen_server, nolink, Module, Args, Options) -> gen_server:start(Module, Args, Options).

start(gen_server, link, Name, Module, Args, Options) -> gen_server:start_link(Name, Module, Args, Options);
start(gen_server, monitor, Name, Module, Args, Options) -> gen_server:start_monitor(Name, Module, Args, Options);
start(gen_server, nolink, Name, Module, Args, Options) -> gen_server:start(Name, Module, Args, Options).
