static bool
ProfileNameValid(const char* Name)
{
    size_t Size = strlen(Name);
    if (!Size || Size >= PROFILE_NAME_CAPACITY)
        return false;

    for (size_t i = 0; i < Size; ++i) {
        if (!((Name[i] >= 'a' && Name[i] <= 'z') || (Name[i] >= 'A' && Name[i] <= 'Z') ||
              (Name[i] >= '0' && Name[i] <= '9') || Name[i] == '-' || Name[i] == '_'))
            return false;
    }

    return true;
}
