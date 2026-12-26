static void
StdioBinary(FILE* File)
{
    _setmode(_fileno(File), _O_BINARY);
}
