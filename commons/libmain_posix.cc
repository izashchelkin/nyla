int
main(int ArgCount, char** Args)
{
    StdArgs = std_args{ArgCount, Args};
    LibStart();
    UserMain();

    return 0;
}
