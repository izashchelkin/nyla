float4
DrawColor(uint color)
{
    float3 srgb = float3((color >> 16) & 255, (color >> 8) & 255, color & 255) / 255.0;
    float3 rgb = float3(srgb.r <= 0.04045 ? srgb.r / 12.92 : pow((srgb.r + 0.055) / 1.055, 2.4),
                        srgb.g <= 0.04045 ? srgb.g / 12.92 : pow((srgb.g + 0.055) / 1.055, 2.4),
                        srgb.b <= 0.04045 ? srgb.b / 12.92 : pow((srgb.b + 0.055) / 1.055, 2.4));
    rgb *= color & (1u << 24) ? 0.5 : 1;
    float alpha = color & (1u << 26) ? 0.55 : 1;
    alpha = color & (1u << 25) ? -1 : alpha;
    return float4(rgb, alpha);
}
