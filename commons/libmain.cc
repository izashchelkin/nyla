static void
LibStart()
{
    ASSERT_ALWAYS(Mems || InitMemories());

#if defined(INCLUDER_WINS)
    Init1();
#endif
    UserInit1();
#if defined(INCLUDER_WINDOWED)
    Init2();
#endif
#if defined(INCLUDER_WINS)
    UserInit2();
#endif
}
