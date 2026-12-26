static void
LibStart()
{
    if (!Mems && !InitMemories())
        abort();

    UserInit();
}
