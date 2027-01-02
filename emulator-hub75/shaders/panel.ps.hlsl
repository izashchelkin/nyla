struct Panel
{
    float2 center;
    float  pitch;
    uint   textureIndex;
    float3 right;
    float  perspective;
    float3 down;
    int    columns;
    float3 eye;
    int    rows;
    float4 lights[32];
};

ConstantBuffer<Panel> panel : register(b2, space0);
Texture2D textures[] : register(t0, space1);

struct Pixel
{
    float2 glowCoord;
    bool   glowDone;
    float3 glow;
    bool   tableDone;
    float3 table;
};

#define RADIUS 0.39
#define SHOULDER 0.60
#define FLAT 0.345
#define LIP 0.14
#define KEY_SLOPE float2(-0.74, -0.91)

bool
Inside(int2 cell)
{
    return all(cell >= 0) && all(cell < int2(panel.columns, panel.rows));
}

float3
Duty(int2 cell)
{
    if (!Inside(cell))
        return 0;

    return textures[panel.textureIndex].Load(int3(cell, 0)).rgb;
}

float
Spot(float2 p)
{
    return exp2(-dot(p, p));
}

float3
Glow(float2 coord)
{
    int2 cell = int2(floor(coord - 0.5));
    float2 p = frac(coord - 0.5);
    float2 near = exp2(-7 * p * p);
    float2 far = exp2(-7 * (1 - p) * (1 - p));

    return Duty(cell) * near.x * near.y + Duty(cell + int2(1, 0)) * far.x * near.y +
           Duty(cell + int2(0, 1)) * near.x * far.y + Duty(cell + 1) * far.x * far.y;
}

float3
PixelGlow(inout Pixel pixel)
{
    if (!pixel.glowDone) {
        pixel.glow     = 0.18 * Glow(pixel.glowCoord);
        pixel.glowDone = true;
    }

    return pixel.glow;
}

float
Barrel(float2 base, float2 slope, float radius, float top, out float3 normal)
{
    float a = max(dot(slope, slope), 1e-10);
    float b = dot(base, slope);
    float c = dot(base, base) - radius * radius;
    float d = b * b - a * c;
    float z = (sqrt(max(d, 0)) - b) / a;
    float2 cap = base + top * slope;
    if (dot(cap, cap) <= radius * radius) {
        normal = float3(0, 0, 1);
        return top;
    }

    normal = float3((base + z * slope) / radius, 0);
    return d >= 0 && z < top ? z : -1;
}

float
Lens(float2 base, float2 slope, out float3 normal)
{
    float2 offset = base + SHOULDER * slope;
    float a = 1 + dot(slope, slope);
    float b = dot(offset, slope);
    float c = dot(offset, offset) - RADIUS * RADIUS;
    float d = b * b - a * c;
    float h = (sqrt(max(d, 0)) - b) / a;
    float z;
    if (d >= 0 && h >= 0) {
        normal = float3(offset + slope * h, h) / RADIUS;
        z = SHOULDER + h;
    } else {
        z = Barrel(base, slope, RADIUS, SHOULDER, normal);
    }

    if (z >= LIP && base.x + slope.x * z > FLAT) {
        z = (FLAT - base.x) / max(slope.x, 1e-7);
        float3 p = float3(base + slope * z, max(z - SHOULDER, 0));
        if (slope.x <= 0 || dot(p, p) > RADIUS * RADIUS)
            z = -1;

        normal = float3(1, 0, 0);
    }

    if (z >= LIP)
        return z;

    z = Barrel(base, slope, 0.46, LIP, normal);
    if (z >= 0 && base.x + slope.x * z > FLAT) {
        z = (FLAT - base.x) / max(slope.x, 1e-7);
        float2 p = base + slope * z;
        if (slope.x <= 0 || dot(p, p) > 0.46 * 0.46)
            return -1;

        normal = float3(1, 0, 0);
    }

    return z;
}

float
Shadow(float3 p, int2 cell)
{
    float2 q = p.xy + KEY_SLOPE * max(SHOULDER - p.z, 0);
    int2 other = int2(round(q));
    if (!Inside(cell + other))
        return 1;

    float3 delta = p - float3(other, SHOULDER);
    float3 sun = normalize(float3(KEY_SLOPE, 1));
    float3 closest = delta + sun * max(-dot(delta, sun), 0);
    float distance = min(length(closest), length(q - other));
    return lerp(0.1, 1, smoothstep(0.24, 0.56, distance));
}

float
Hash(float2 p)
{
    float3 h = frac(p.xyx * float3(0.1031, 0.1030, 0.0973));
    h += dot(h, h.yzx + 33.33);
    return frac((h.x + h.y) * h.z);
}

float3
FrostedResin(float3 p, float3 normal, float3 view, int2 cell)
{
    float3 key = normalize(float3(KEY_SLOPE, 1));
    float facing = saturate(dot(normal, view));
    float height = smoothstep(0, 0.94, p.z);
    float shadow = p.z >= SHOULDER ? 1 : Shadow(p, cell);
    float diffuse = saturate(0.18 + 0.82 * dot(normal, key)) * shadow;
    float sheen = pow(saturate(dot(normal, normalize(key + view))), 6) * shadow;
    float3 resin = float3(0.78, 0.86, 1) * (0.002 + 0.008 * height + 0.018 * diffuse + 0.009 * sheen);
    float3 texel = floor(p * 92);
    float grain = Hash(texel.xy + texel.z * float2(23, 71) + cell * 113);
    resin *= 0.85 + 0.3 * grain;

    int2 side = int2(normal.x < 0 ? -1 : 1, normal.y < 0 ? -1 : 1);
    float3 spill = Duty(cell + int2(side.x, 0)) * normal.x * normal.x
                 + Duty(cell + int2(0, side.y)) * normal.y * normal.y;
    resin += spill * (0.025 + 0.055 * height) * (1 - 0.7 * normal.z);

    float core = height * (0.35 + 0.65 * facing) * (0.5 + 0.5 * normal.z);
    float emission = 0.06 + 0.28 * height + 0.64 * core * core;
    return resin + Duty(cell) * emission * (0.96 + 0.08 * grain);
}

float
Noise(float2 p)
{
    float2 cell = floor(p);
    float2 f = smoothstep(0, 1, frac(p));
    return lerp(lerp(Hash(cell), Hash(cell + float2(1, 0)), f.x),
                lerp(Hash(cell + float2(0, 1)), Hash(cell + 1), f.x), f.y);
}

float3
Irradiance(float3 p, float3 normal)
{
    if (p.z <= SHOULDER)
        return 0;

    float2 size = float2(panel.columns, panel.rows);
    float3 sum = 0;
    [unroll]
    for (int i = 0; i < 32; ++i) {
        float2 center = ((float2(i % 8, i / 8) + 0.5) / float2(8, 4) - 0.5) * size;
        float3 delta = float3(center, SHOULDER) - p;
        float inv = 1 / (dot(delta, delta) + 20);
        sum += panel.lights[i].rgb * (max(dot(delta, normal), 0) * inv * inv);
    }

    return sum * ((p.z - SHOULDER) / 255);
}

#define DESK_Y (panel.rows * 0.5 + 3.5)
#define FOOT_X (panel.columns * 0.34)

float3
Wall(float2 p)
{
    float3 ambient = float3(0.005, 0.007, 0.012) * Spot((p + float2(34, 30)) / 86);
    float plaster = 0.72 + 0.25 * Noise(p * 0.13) + 0.28 * Noise(p * 4);
    float corner = 0.16 + 0.84 * smoothstep(0, 17, DESK_Y - p.y);
    return ambient * plaster * corner;
}

float
Grain(float2 p)
{
    p.y += 1.1 * Noise(p * 0.055) + 0.17 * Noise(p * float2(0.13, 0.43));
    float bands = Noise(p * float2(0.05, 0.62));
    float fibers = Noise(p * float2(0.31, 5.8));
    return 0.52 + 0.42 * bands + 0.42 * fibers + 0.2 * Noise(p * float2(1.7, 14));
}

float3
Table(float3 p, inout Pixel pixel)
{
    float grain = Grain(p.xz);
    float2 foot = abs(float2(abs(p.x) - FOOT_X, p.z + 1));
    float contact = length(max(foot - float2(3.5, 6), 0));
    float shadow = 1 - 0.96 * exp2(-contact * 1.25);
    float2 board = max(abs(p.xz + float2(0, 1)) - float2(panel.columns * 0.5, 1.25), 0);
    shadow *= 1 - 0.84 * exp2(-length(board) * 0.25);
    if (!pixel.tableDone) {
        pixel.table     = Irradiance(p, float3(0, -1, 0));
        pixel.tableDone = true;
    }

    float3 ambient = float3(0.025, 0.014, 0.009) * Spot(p.xz / 95);
    float3 wood = ambient + float3(0.34, 0.29, 0.24) * pixel.table;
    return wood * grain * shadow * (0.22 + 0.78 * smoothstep(-38, -22, p.z));
}

float
Box(float3 origin, float3 invEye, float3 center, float3 extent, out float3 normal)
{
    float3 t = (origin - center) * invEye;
    float3 r = extent * abs(invEye);
    float3 near = t - r;
    float3 far = t + r;
    float start = max(near.x, max(near.y, near.z));
    float end = min(far.x, min(far.y, far.z));
    normal = step(start, near) * sign(invEye);
    return start <= end ? start : 1e6;
}

float3
Room(float3 origin, float3 eye, inout Pixel pixel)
{
    float3 invEye = 1 / (eye + 1e-7);
    float3 size = float3(panel.columns * 0.5 + 0.55, panel.rows * 0.5 + 0.55, 1.25);
    float3 n;
    float t = Box(origin, invEye, float3(0, 0, -1.25), size, n);
    if (t < 1e6) {
        float3 p = origin - t * eye;
        float3 edge = size - abs(p + float3(0, 0, 1.25)) + abs(n);
        float bevel = 1 - smoothstep(0, 0.22, min(edge.x, min(edge.y, edge.z)));
        return float3(0.7, 0.8, 1) * (0.006 + max(-n.y, 0) * 0.018 + 0.045 * bevel);
    }

    for (int i = -1; i <= 1; i += 2) {
        t = Box(origin, invEye, float3(i * FOOT_X, DESK_Y - 1.5, -1), float3(3.5, 1.5, 6), n);
        if (t < 1e6) {
            float3 p = origin - t * eye;
            float2 edge = float2(3.5, 6) - abs(p.xz - float2(i * FOOT_X, -1)) + abs(n.xz);
            float bevel = 1 - smoothstep(0, 0.18, min(edge.x, edge.y));
            float shade = 0.35 + 0.65 * smoothstep(0, 4, abs(p.z + 1));
            float3 metal = float3(0.7, 0.8, 1) * (0.006 + max(-n.y, 0) * 0.018 + 0.04 * bevel);
            return (metal + 0.09 * Irradiance(p, n)) * shade;
        }
    }

    float width = panel.columns * 0.5 + 66;
    float front = 50 * smoothstep(0, 0.1, DESK_Y * panel.perspective - panel.eye.y);
    t = Box(origin, invEye, float3(0, DESK_Y + 2.5, (front - 38) * 0.5), float3(width, 2.5, (front + 38) * 0.5), n);
    if (t < 1e6) {
        float3 p = origin - t * eye;
        if (n.y < 0)
            return Table(p, pixel);

        float edge = 1 - smoothstep(0, 0.3, p.y - DESK_Y);
        float shade = n.y > 0 ? 0.18 : 0.7 + edge;
        return float3(0.013, 0.007, 0.005) * shade * Grain(float2(p.x + p.z, p.y));
    }

    for (int j = -1; j <= 1; j += 2) {
        float3 leg = float3(j * (width - 10), DESK_Y + 57, front - 8);
        t = Box(origin, invEye, leg, float3(4, 52, 4), n);
        if (t < 1e6) {
            float y = origin.y - t * eye.y - DESK_Y;
            return float3(0.009, 0.006, 0.005) * (0.55 + 0.45 * n.z) * exp2(-y / 38);
        }
    }

    if (eye.z < 0.01)
        return 0;

    float2 wall = origin.xy - (origin.z + 38) * eye.xy / eye.z;
    return Wall(wall);
}

float3
DetailedPanel(float2 board, float2 slope, float3 eye, inout Pixel pixel)
{
    int2 cell = int2(floor(board + slope));
    int2 step = int2(slope.x > 0 ? -1 : 1, slope.y > 0 ? -1 : 1);
    float2 delta = 1 / max(abs(slope), 1e-7);
    float2 edge = 0.5 + step * (cell + 0.5 - board - slope);
    float2 next = edge * delta;
    [loop]
    for (int i = 0; i < 10; ++i) {
        if (Inside(cell)) {
            float2 base = board - (cell + 0.5);
            float3 normal;
            float z = Lens(base, slope, normal);
            if (z >= 0) {
                float3 p = float3(base + z * slope, z);
                return FrostedResin(p, normal, normalize(eye), cell) + PixelGlow(pixel);
            }
        }

        if (min(next.x, next.y) >= 1)
            break;

        if (next.x < next.y) {
            cell.x += step.x;
            next.x += delta.x;
        } else {
            cell.y += step.y;
            next.y += delta.y;
        }
    }

    cell = int2(floor(board));
    if (Inside(cell)) {
        float2 p = frac(board) - 0.5;
        return 0.001 + 0.009 * Shadow(float3(p, 0), cell) + PixelGlow(pixel);
    }

    return -1;
}

float2
LensIntegral(float2 p)
{
    p = clamp(p, -1, 1);
    return p * (1 - p * p / 3);
}

float
LensWeight(float2 offset, float2 extent, float radius)
{
    float2 weight = radius * (LensIntegral((offset + extent) / radius) -
                              LensIntegral((offset - extent) / radius)) / (2 * extent);
    return weight.x * weight.y;
}

float3
FilteredPanel(float2 board, float2 slope, float2 extent)
{
    float2 coord = board + slope * SHOULDER;
    if (!Inside(int2(floor(board))) && !Inside(int2(floor(coord))))
        return -1;

    int2 first = max(int2(floor(coord - extent - 0.25)), 0);
    int2 last = min(int2(floor(coord + extent + 0.25)), int2(panel.columns, panel.rows) - 1);
    float3 color = 0.004;
    [loop]
    for (int y = first.y; y <= last.y; ++y) {
        [loop]
        for (int x = first.x; x <= last.x; ++x) {
            int2 cell = int2(x, y);
            float2 offset = coord - (cell + 0.5);
            float lens = LensWeight(offset, extent, 0.46);
            float glow = LensWeight(offset, extent, 0.75);
            color += float3(0.026, 0.029, 0.034) * lens +
                     Duty(cell) * (0.85 * lens + 0.13 * glow);
        }
    }

    return color;
}

float3
Origin(float2 position)
{
    float2 screen = (position - panel.center) / panel.pitch;
    return panel.right * screen.x + panel.down * screen.y;
}

float2
Board(float3 origin, float2 slope)
{
    return origin.xy - origin.z * slope + float2(panel.columns, panel.rows) * 0.5;
}

float3
PanelColor(float3 origin, float3 eye, inout Pixel pixel)
{
    if (eye.z < 0.1)
        return -1;

    float2 slope = eye.xy / eye.z;
    float2 size = float2(panel.columns, panel.rows);
    float2 board = Board(origin, slope);
    if (any(abs(board - size * 0.5) > size * 0.5 + abs(slope)))
        return -1;

    float2 dx = panel.right.xy - panel.right.z * slope;
    float2 dy = panel.down.xy - panel.down.z * slope;
    float2 footprint = (abs(dx) + abs(dy)) * ((panel.eye.z - SHOULDER * panel.perspective) / (eye.z * panel.pitch));
    float lod = smoothstep(0.35, 0.8, max(footprint.x, footprint.y));
    if (lod <= 0)
        return DetailedPanel(board, slope, eye, pixel);

    float3 filtered = FilteredPanel(board, slope, max(footprint * 0.25, 1e-4));
    if (lod >= 1)
        return filtered;

    float3 detailed = DetailedPanel(board, slope, eye, pixel);
    if (detailed.x < 0 || filtered.x < 0)
        return detailed;

    return lerp(detailed, filtered, lod);
}

float4
main(float4 position : SV_Position)
    : SV_Target
{
    float3 center = Origin(position.xy);
    float3 ray    = panel.eye - center * panel.perspective;
    float2 slope  = ray.xy / max(ray.z, 0.1);

    Pixel pixel;
    pixel.glowCoord = Board(center, slope) + slope * 0.68;
    pixel.glowDone  = false;
    pixel.glow      = 0;
    pixel.tableDone = false;
    pixel.table     = 0;

    float2 offset = float2(0.125, 0.375);
    float3 color = 0;
    [loop]
    for (int i = 0; i < 4; ++i) {
        float3 origin = Origin(position.xy + offset);
        float3 eye = panel.eye - origin * panel.perspective;
        float3 led = PanelColor(origin, eye, pixel);
        if (led.x < 0)
            led = Room(origin, eye, pixel);

        color += led;
        offset = float2(offset.y, -offset.x);
    }

    return float4(color * 0.25, 1);
}
