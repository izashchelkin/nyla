static float
HueChannel(float H, float Offset)
{
    float P = AbsF32(fmodf(MulAdd32(H, 6.0f, Offset), 6.0f) - 3.0f);

    return CLAMP(P - 1.0f, 0.0f, 1.0f);
}

static float3
HsvToRgb(float H, float S, float V)
{
    float R = HueChannel(H, 0.0f);
    float G = HueChannel(H, 4.0f);
    float B = HueChannel(H, 2.0f);

    return float3{V * MulAdd32(S, R, 1.0f - S), V * MulAdd32(S, G, 1.0f - S), V * MulAdd32(S, B, 1.0f - S)};
}

static float3
RgbToHsv(float R, float G, float B)
{
    float Max = MAX(R, MAX(G, B));
    float Min = MIN(R, MIN(G, B));
    float Delta = Max - Min;
    float H = 0.0f;

    if (Delta > 0.0f) {
        if (Max == R)
            H = fmodf((G - B) / Delta, 6.0f);
        else if (Max == G)
            H = (B - R) / Delta + 2.0f;
        else
            H = (R - G) / Delta + 4.0f;

        H /= 6.0f;
        if (H < 0.0f)
            H += 1.0f;
    }

    return float3{H, Max > 0.0f ? Delta / Max : 0.0f, Max};
}
