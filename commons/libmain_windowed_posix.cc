int
main(int ArgCount, char** Args)
{
    StdArgs = std_args{ArgCount, Args};
    LibStart();
    Init1();
    UserMain();

    return 0;
}
