%% Added to AtomVM's module file.

%% What Elixir's File uses of OTP's file module, made with AtomVM's POSIX functions.
read_file(Path) -> read_file(Path, []).

read_file(Path, _Options) ->
    case atomvm:posix_open(Path, [o_rdonly]) of
        {ok, Fd} ->
            Result = read_all(Fd, []),
            ok = atomvm:posix_close(Fd),
            Result;
        Error ->
            Error
    end.

read_all(Fd, Parts) ->
    case atomvm:posix_read(Fd, 65536) of
        {ok, Data} -> read_all(Fd, [Data | Parts]);
        eof -> {ok, iolist_to_binary(lists:reverse(Parts))};
        Error -> Error
    end.

write_file(Path, Data) -> write_file(Path, Data, []).

write_file(Path, Data, Modes) ->
    Flags =
        case lists:member(append, Modes) of
            true -> [o_wronly, o_creat, o_append];
            false -> [o_wronly, o_creat, o_trunc]
        end,
    case atomvm:posix_open(Path, Flags, 8#644) of
        {ok, Fd} ->
            Result = write_all(Fd, iolist_to_binary(Data)),
            ok = atomvm:posix_close(Fd),
            Result;
        Error ->
            Error
    end.

write_all(_Fd, <<>>) ->
    ok;
write_all(Fd, Data) ->
    case atomvm:posix_write(Fd, Data) of
        {ok, Written} -> write_all(Fd, binary:part(Data, Written, byte_size(Data) - Written));
        Error -> Error
    end.

list_dir(Path) ->
    case list_dir_all(Path) of
        {ok, Names} -> {ok, [binary_to_list(Name) || Name <- Names]};
        Error -> Error
    end.

list_dir_all(Path) ->
    case atomvm:posix_opendir(Path) of
        {ok, Dir} ->
            Names = read_dir(Dir, []),
            ok = atomvm:posix_closedir(Dir),
            {ok, Names};
        Error ->
            Error
    end.

read_dir(Dir, Names) ->
    case atomvm:posix_readdir(Dir) of
        {ok, {dirent, _Inode, Name}} when Name =:= <<".">>; Name =:= <<"..">> -> read_dir(Dir, Names);
        {ok, {dirent, _Inode, Name}} -> read_dir(Dir, [Name | Names]);
        eof -> lists:reverse(Names)
    end.

delete(Path) -> atomvm:posix_unlink(Path).

delete(Path, _Options) -> delete(Path).

make_dir(Path) -> atomvm:posix_mkdir(Path, 8#755).

del_dir(Path) -> atomvm:posix_rmdir(Path).

rename(From, To) -> atomvm:posix_rename(From, To).

%% The #file_info{} record of OTP: size, type, access, times, mode, links, devices, inode, uid, gid
read_file_info(Path) -> read_file_info(Path, []).

read_file_info(Path, _Options) ->
    case atomvm:posix_stat(Path) of
        {ok, #{st_mode := Mode} = Stat} ->
            Type =
                case Mode band 8#170000 of
                    8#040000 -> directory;
                    8#100000 -> regular;
                    8#120000 -> symlink;
                    _ -> other
                end,
            #{st_size := Size, st_atime_s := Atime, st_mtime_s := Mtime, st_ctime_s := Ctime} = Stat,
            #{st_nlink := Links, st_dev := Device, st_ino := Inode, st_uid := Uid, st_gid := Gid} = Stat,
            {ok, {file_info, Size, Type, read_write, Atime, Mtime, Ctime, Mode, Links, Device, 0, Inode, Uid, Gid}};
        Error ->
            Error
    end.

read_link_info(Path) -> read_file_info(Path).

read_link_info(Path, Options) -> read_file_info(Path, Options).
