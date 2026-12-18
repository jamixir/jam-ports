%% Added to AtomVM's module binary.

%% binary:matches/2,3 of OTP, which String.replace and String.split use.
matches(Subject, Pattern) -> matches(Subject, Pattern, []).

matches(Subject, Pattern, Options) ->
    {Start, Stop} =
        case lists:keyfind(scope, 1, Options) of
            {scope, {From, Length}} when Length >= 0 -> {From, From + Length};
            {scope, {From, Length}} -> {From + Length, From};
            false -> {0, byte_size(Subject)}
        end,
    matches_from(Subject, Pattern, Start, Stop, []).

matches_from(Subject, Pattern, Start, Stop, Found) when Start < Stop ->
    case binary:match(Subject, Pattern, [{scope, {Start, Stop - Start}}]) of
        {Position, Length} when Length > 0 -> matches_from(Subject, Pattern, Position + Length, Stop, [{Position, Length} | Found]);
        {Position, 0} -> matches_from(Subject, Pattern, Position + 1, Stop, Found);
        nomatch -> lists:reverse(Found)
    end;
matches_from(_Subject, _Pattern, _Start, _Stop, Found) ->
    lists:reverse(Found).
