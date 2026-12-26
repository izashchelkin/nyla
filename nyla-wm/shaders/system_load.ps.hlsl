#include "system_load.hlsli"
#include "srgb.hlsli"

#define SYSTEM_LOAD_COLOR_BACKGROUND 0x0C0C0C
#define SYSTEM_LOAD_COLOR_GUIDE 0x1C1C1C
#define SYSTEM_LOAD_COLOR_CPU_USER 0x3AA0FF
#define SYSTEM_LOAD_COLOR_CPU_NICE 0x2C6FB0
#define SYSTEM_LOAD_COLOR_CPU_SYSTEM 0xFF8A30
#define SYSTEM_LOAD_COLOR_MEMORY_USED 0x38D860
#define SYSTEM_LOAD_COLOR_MEMORY_CACHE 0x23803F
#define SYSTEM_LOAD_COLOR_IO_READ 0xFFE040
#define SYSTEM_LOAD_COLOR_IO_WRITE 0xFF4FD8
#define SYSTEM_LOAD_COLOR_DOWNLOAD 0x28DCEB
#define SYSTEM_LOAD_COLOR_UPLOAD 0xAC85FF
#define SYSTEM_LOAD_COLOR_PRESSURE_SOME 0xFFB000
#define SYSTEM_LOAD_COLOR_PRESSURE_FULL 0xFF2020

float3
Linear(uint rgb)
{
    return SrgbToLinear(float3((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF) / 255.0);
}

bool
Guide(float height, float level, float pixel)
{
    return abs(height - level - pixel * 0.25) < pixel * 0.5;
}

float4
main(PSInput input)
    : SV_Target
{
    float pixel = abs(ddy(input.height));

    if (input.graph >= SYSTEM_LOAD_GRAPHS) {
        uint color = SYSTEM_LOAD_COLOR_BACKGROUND;
        if (input.height < input.values.y)
            color = SYSTEM_LOAD_COLOR_PRESSURE_FULL;
        else if (input.height < input.values.x)
            color = SYSTEM_LOAD_COLOR_PRESSURE_SOME;

        return float4(Linear(color), 1);
    }

    uint background = SYSTEM_LOAD_COLOR_BACKGROUND;
    if (Guide(input.height, 0.25, pixel) || Guide(input.height, 0.5, pixel) || Guide(input.height, 0.75, pixel))
        background = SYSTEM_LOAD_COLOR_GUIDE;

    if (input.graph >= 2) {
        float offset = abs(input.height - 0.5) * 2;
        bool up = input.height >= 0.5;
        float value = up ? input.values.y : input.values.x;
        uint active = up ? SYSTEM_LOAD_COLOR_IO_WRITE : SYSTEM_LOAD_COLOR_IO_READ;
        if (input.graph == 3)
            active = up ? SYSTEM_LOAD_COLOR_UPLOAD : SYSTEM_LOAD_COLOR_DOWNLOAD;

        uint color = offset < value ? active : background;

        return float4(Linear(color), 1);
    }

    uint colors[6] = {SYSTEM_LOAD_COLOR_CPU_USER,    SYSTEM_LOAD_COLOR_CPU_NICE,     SYSTEM_LOAD_COLOR_CPU_SYSTEM,
                      SYSTEM_LOAD_COLOR_MEMORY_USED, SYSTEM_LOAD_COLOR_MEMORY_CACHE, SYSTEM_LOAD_COLOR_BACKGROUND};
    uint color = background;
    float edge = 0;
    for (uint k = 0; k < 3; ++k) {
        float next = edge + input.values[k];
        if (input.height >= edge && input.height < next)
            color = colors[input.graph * 3 + k];

        edge = next;
    }

    return float4(Linear(color), 1);
}
