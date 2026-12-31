Shader "Blooded/NewYearSky" {
    Properties {
        _Exposure ("Exposure", Float) = 1.0
        _Midnight ("Midnight (show seconds)", Float) = 150
    }
    SubShader {
        Tags { "Queue"="Background" "RenderType"="Opaque" "IgnoreProjector"="True" }
        Cull Off
        ZWrite Off
        Pass {
            CGPROGRAM
            #pragma vertex vert
            #pragma fragment frag
            #pragma target 3.0
            #include "UnityCG.cginc"

            float4 _SillyShow;
            float _Exposure;
            float _Midnight;

            struct v2f {
                float4 pos : SV_POSITION;
                float3 dir : TEXCOORD0;
            };

            v2f vert (appdata_base v) {
                v2f o;
                o.pos = UnityObjectToClipPos(v.vertex);
                o.dir = normalize(v.vertex.xyz);
                return o;
            }

            // ------------------------------------------------------------ hashes and noise
            float hash11(float p) {
                p = frac(p * 0.1031);
                p *= p + 33.33;
                p *= p + p;
                return frac(p);
            }

            float hash21(float2 p) {
                float3 p3 = frac(float3(p.xyx) * 0.1031);
                p3 += dot(p3, p3.yzx + 33.33);
                return frac((p3.x + p3.y) * p3.z);
            }

            float hash31(float3 p3) {
                p3 = frac(p3 * 0.1031);
                p3 += dot(p3, p3.zyx + 31.32);
                return frac((p3.x + p3.y) * p3.z);
            }

            float vnoise3(float3 p) {
                float3 i = floor(p);
                float3 f = frac(p);
                f = f * f * (3.0 - 2.0 * f);
                float a = hash31(i);
                float b = hash31(i + float3(1.0, 0.0, 0.0));
                float c = hash31(i + float3(0.0, 1.0, 0.0));
                float d = hash31(i + float3(1.0, 1.0, 0.0));
                float e = hash31(i + float3(0.0, 0.0, 1.0));
                float g = hash31(i + float3(1.0, 0.0, 1.0));
                float h = hash31(i + float3(0.0, 1.0, 1.0));
                float k = hash31(i + float3(1.0, 1.0, 1.0));
                return lerp(lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y),
                            lerp(lerp(e, g, f.x), lerp(h, k, f.x), f.y), f.z);
            }

            float fbm3(float3 p) {
                float v = 0.5 * vnoise3(p);
                v += 0.25 * vnoise3(p * 2.03 + 11.7);
                v += 0.125 * vnoise3(p * 4.01 + 23.1);
                return v;
            }

            float3 palette(float h) {
                float3 c;
                float k = frac(h) * 6.0;
                if (k < 1.0) c = lerp(float3(1.0, 0.82, 0.35), float3(1.0, 0.25, 0.22), k);
                else if (k < 2.0) c = lerp(float3(1.0, 0.25, 0.22), float3(1.0, 0.45, 0.85), k - 1.0);
                else if (k < 3.0) c = lerp(float3(1.0, 0.45, 0.85), float3(0.45, 0.85, 1.0), k - 2.0);
                else if (k < 4.0) c = lerp(float3(0.45, 0.85, 1.0), float3(0.5, 1.0, 0.6), k - 3.0);
                else if (k < 5.0) c = lerp(float3(0.5, 1.0, 0.6), float3(1.0, 0.93, 0.72), k - 4.0);
                else c = lerp(float3(1.0, 0.93, 0.72), float3(1.0, 0.82, 0.35), k - 5.0);
                return c;
            }

            // ------------------------------------------------------------ stars, galaxy, moon, meteors
            float3 StarLayer(float3 dir, float scale, float density, float size, float t, float seed) {
                float3 p = dir * scale;
                float3 cell = floor(p);
                float3 f = frac(p) - 0.5;
                float h = hash31(cell + seed);
                float3 off = float3(hash31(cell + seed + 3.1), hash31(cell + seed + 7.3), hash31(cell + seed + 9.9)) - 0.5;
                float d = length(f - off * 0.72);
                float s = step(density, h) * saturate(1.0 - d * size);
                float tw = 0.65 + 0.35 * sin(t * (1.2 + h * 2.6) + h * 60.0);
                float temp = hash31(cell + seed + 17.0);
                float3 tint = lerp(float3(1.0, 0.82, 0.62), float3(0.66, 0.8, 1.0), temp);
                float bright = 0.55 + 0.9 * frac(h * 13.37);
                return tint * s * s * tw * bright;
            }

            float3 Galaxy(float3 dir) {
                float3 n = normalize(float3(0.34, 0.82, 0.46));
                float lat = dot(dir, n);
                float band = exp(-lat * lat / 0.030);
                float core = exp(-lat * lat / 0.008);
                float clouds = fbm3(dir * 3.2);
                float dust = smoothstep(0.38, 0.72, fbm3(dir * 7.5 + 4.0));
                float density = band * (0.35 + 0.9 * clouds) * (1.0 - 0.55 * dust * band);
                float3 colour = lerp(float3(0.10, 0.14, 0.34), float3(0.42, 0.26, 0.40), clouds);
                colour = lerp(colour, float3(0.62, 0.50, 0.38), core * 0.55);
                return colour * density * 0.55;
            }

            float3 Moon(float3 dir) {
                float3 m = normalize(float3(-0.46, 0.40, 0.79));
                float3 right = normalize(cross(m, float3(0.0, 1.0, 0.0)));
                float3 up = cross(right, m);
                float d = dot(dir, m);
                float ang = acos(clamp(d, -1.0, 1.0));
                float rad = 0.046;
                float disc = 1.0 - smoothstep(rad - 0.0012, rad + 0.0008, ang);
                float3 local = dir - m * d;
                float2 uv = float2(dot(local, right), dot(local, up)) / rad;
                float maria = smoothstep(0.42, 0.62, fbm3(float3(uv * 1.6, 3.3)));
                float craters = vnoise3(float3(uv * 7.0, 1.7));
                float shade = 0.80 + 0.22 * (uv.x * 0.35 + uv.y * 0.2);
                float3 surface = lerp(float3(0.92, 0.90, 0.82), float3(0.55, 0.57, 0.62), maria * 0.8);
                surface *= (0.88 + 0.18 * craters) * shade;
                float glow = exp(-ang * 11.0) * 0.30 + exp(-ang * 3.2) * 0.07;
                return surface * disc * 1.25 + float3(0.62, 0.70, 0.95) * glow;
            }

            float SegDist(float3 p, float3 a, float3 b) {
                float3 ab = b - a;
                float h = saturate(dot(p - a, ab) / max(dot(ab, ab), 0.000001));
                return length(p - (a + ab * h));
            }

            float3 Meteors(float3 dir, float t) {
                float3 sum = float3(0.0, 0.0, 0.0);
                for (int m = 0; m < 2; m++) {
                    float period = 6.5 + float(m) * 3.1;
                    float slot = floor(t / period + float(m) * 0.37);
                    float local = (t / period + float(m) * 0.37 - slot) * period;
                    float life = 0.75;
                    if (local < life) {
                        float h1 = hash11(slot * 4.17 + float(m) * 31.0);
                        float h2 = hash11(slot * 2.31 + float(m) * 17.0 + 5.0);
                        float h3 = hash11(slot * 7.77 + float(m) * 9.0 + 1.0);
                        float az = (h1 - 0.5) * 5.2;
                        float el = 0.35 + h2 * 0.85;
                        float3 head0 = normalize(float3(cos(el) * sin(az), sin(el), cos(el) * cos(az)));
                        float3 vel = normalize(float3(h3 - 0.5, -0.55 - h2 * 0.2, h1 - 0.5)) * 0.55;
                        float u = local / life;
                        float3 head = normalize(head0 + vel * u * 0.6);
                        float3 tail = normalize(head0 + vel * max(u - 0.22, 0.0) * 0.6);
                        float d = SegDist(dir, tail, head);
                        float fade = sin(u * 3.14159);
                        float streak = exp(-d * d / 0.0000035) * fade;
                        sum += float3(0.85, 0.92, 1.0) * streak * 1.6;
                    }
                }
                return sum;
            }

            // ------------------------------------------------------------ fireworks
            float3 burst(float3 dir, float3 center, float age, float3 col, float seed, float size, float kind) {
                float3 o = float3(0.0, 0.0, 0.0);
                if (age < 0.0) {
                    // launch trail rising from the horizon
                    float rise = saturate((age + 0.75) / 0.75);
                    float e = rise * rise * (3.0 - 2.0 * rise);
                    float3 launch = normalize(float3(center.x, 0.02, center.z));
                    float3 head = normalize(lerp(launch, center, e));
                    float3 tail = normalize(lerp(launch, center, max(e - 0.16, 0.0)));
                    float d = SegDist(dir, tail, head);
                    float dh = length(dir - head);
                    float streak = exp(-d * d / 0.000030) * 0.7 + exp(-dh * dh / 0.00006) * 1.6;
                    return float3(1.0, 0.82, 0.5) * streak * saturate(rise * 2.0);
                }
                float life = 3.3;
                float p = age / life;
                float reach = size * (0.42 * (1.0 - exp(-age * 2.4)) + 0.06 * p);
                float d0 = dot(dir, center);
                float reachMax = min(reach + 0.42, 3.0);
                if (d0 < cos(reachMax)) return o;
                float droop = (kind < 0.5 ? 0.05 : (kind < 1.5 ? 0.34 : 0.10)) * p * p;
                float3 q = normalize(dir + float3(0.0, droop, 0.0));
                float theta = acos(clamp(dot(q, center), -1.0, 1.0));
                float width = 0.020 + 0.075 * p;
                float ring = exp(-pow((theta - reach) / width, 2.0));
                float inner = exp(-pow((theta - reach * 0.56) / (width * 0.8), 2.0)) * (kind > 1.5 ? 1.0 : 0.0);
                float fade = pow(saturate(1.0 - p), 1.6);
                float core = exp(-theta * theta / 0.004) * exp(-age * 7.0);
                float3 axis = normalize(cross(center, float3(0.0, 1.0, 0.13)));
                float3 side = cross(center, axis);
                float phi = atan2(dot(q, side), dot(q, axis));
                float rays = 0.45 + 0.55 * sin(phi * (33.0 + kind * 13.0) + seed * 21.0 + age * 1.5);
                float fine = 0.5 + 0.5 * sin(phi * 91.0 - seed * 13.0);
                float shape = ring + inner * 0.8;
                float glow = shape * (0.35 + 0.65 * fine) * max(rays, 0.0) * fade;
                float spark = pow(fine, 6.0) * shape * fade;
                float3 hot = float3(1.0, 0.96, 0.88);
                float3 tint = (kind > 0.5 && kind < 1.5) ? lerp(col, float3(1.0, 0.78, 0.36), 0.6) : col;
                return tint * (glow * 1.15 + core * 1.6) + hot * (spark * 0.9 + core * 0.9);
            }

            float3 Volley(float3 dir, float t, float s0, float dt, float count, float idBase, float sizeBase, float wide, int need) {
                float3 sum = float3(0.0, 0.0, 0.0);
                float k0 = floor((t - s0) / dt) + 1.0;
                for (int j = 0; j < 14; j++) {
                    if (j >= need) break;
                    float k = k0 - float(j);
                    if (k < 0.0 || k >= count) continue;
                    float start = s0 + k * dt;
                    float age = t - start;
                    if (age < -0.75 || age > 3.3) continue;
                    float id = idBase + k;
                    float h1 = hash11(id * 7.13 + 3.71);
                    float h2 = hash11(id * 3.31 + 1.97);
                    float h3 = hash11(id * 5.77 + 9.13);
                    float h4 = hash11(id * 1.93 + 4.41);
                    float az = (h1 - 0.5) * (h4 > 0.8 ? 6.28 : wide);
                    float el = 0.28 + h2 * 0.95;
                    float3 center = normalize(float3(cos(el) * sin(az), sin(el), cos(el) * cos(az)));
                    float size = sizeBase * (0.7 + 0.6 * h3);
                    float kind = floor(h4 * 3.0);
                    sum += burst(dir, center, age, palette(h3 + id * 0.17), id * 1.37 + 0.5, size, kind);
                }
                return sum;
            }

            float3 Fireworks(float3 dir, float t, float M) {
                float3 fw = float3(0.0, 0.0, 0.0);
                // quiet pre-midnight bursts, one every few seconds
                fw += Volley(dir, t, 7.0, 4.5, 29.0, 100.0, 0.30, 3.6, 2);
                // the last ten seconds speed up
                fw += Volley(dir, t, M - 10.0, 0.9, 11.0, 200.0, 0.38, 4.2, 5);
                // midnight volley
                fw += Volley(dir, t, M, 0.28, 26.0, 300.0, 0.74, 5.4, 14);
                // celebration
                fw += Volley(dir, t, M + 8.0, 0.9, 42.0, 400.0, 0.48, 4.6, 5);
                // grand finale
                fw += Volley(dir, t, M + 42.0, 0.18, 52.0, 500.0, 0.56, 6.28, 14);
                // gentle outro
                fw += Volley(dir, t, M + 55.0, 2.4, 6.0, 600.0, 0.40, 4.0, 3);
                return fw;
            }

            // ------------------------------------------------------------ the scene above the horizon
            float3 NightSky(float3 dir, float t) {
                float el = dir.y;
                float3 top = float3(0.004, 0.008, 0.030);
                float3 mid = float3(0.020, 0.024, 0.075);
                float3 low = float3(0.100, 0.060, 0.130);
                float3 col = lerp(mid, top, saturate(el * 1.5));
                col = lerp(col, low, saturate(1.0 - abs(el) * 3.4) * 0.85);
                float horizon = exp(-abs(el) * 8.0);
                col += float3(0.42, 0.20, 0.14) * horizon * (0.26 + 0.12 * sin(t * 0.7));
                float up = saturate(el * 2.4 + 0.15);
                col += Galaxy(dir) * up;
                float3 stars = StarLayer(dir, 46.0, 0.74, 3.4, t, 0.0) * 1.6;
                stars += StarLayer(dir, 105.0, 0.80, 4.6, t, 11.0) * 1.2;
                stars += StarLayer(dir, 230.0, 0.86, 5.6, t, 23.0) * 0.9;
                col += stars * up * (1.0 - horizon * 0.7);
                col += Moon(dir);
                col += Meteors(dir, t) * up;
                return col;
            }

            float3 Skyline(float3 dir, float3 col) {
                float el = dir.y;
                float az = atan2(dir.x, dir.z);
                // far hills
                float hills = 0.018 + 0.030 * fbm3(float3(az * 2.4, 3.3, 1.1)) + 0.010 * sin(az * 5.0);
                float hillMask = 1.0 - smoothstep(hills - 0.003, hills + 0.003, el + 0.012);
                col = lerp(col, float3(0.018, 0.022, 0.050), hillMask);
                // city blocks
                float sector = az / 0.085;
                float bid = floor(sector);
                float within = frac(sector);
                float bh = 0.030 + hash11(bid * 1.73 + 4.2) * 0.085;
                float band = el + 0.03;
                if (band < bh && band > -0.06) {
                    float inside = step(0.08, within) * step(within, 0.92);
                    float3 wall = float3(0.008, 0.011, 0.026);
                    float wx = frac(within * 8.0);
                    float wy = frac(band * 260.0);
                    float wid = floor(within * 8.0);
                    float widy = floor(band * 260.0);
                    float wh = hash21(float2(bid * 17.0 + wid, widy * 3.1 + bid));
                    float win = step(0.22, wx) * step(wx, 0.72) * step(0.28, wy) * step(wy, 0.78) * step(0.60, wh);
                    float3 warm = lerp(float3(1.0, 0.68, 0.30), float3(1.0, 0.86, 0.55), hash21(float2(bid, widy)));
                    float3 bcol = wall + warm * win * 0.85;
                    col = lerp(col, bcol, inside);
                }
                return col;
            }

            float3 Scene(float3 dir, float t, float M) {
                float3 col = NightSky(dir, t);
                col += Fireworks(dir, t, M);
                return Skyline(dir, col);
            }

            fixed4 frag (v2f i) : SV_Target {
                float3 dir = normalize(i.dir);
                float t = _SillyShow.x;
                float vis = saturate(_SillyShow.y);
                float flash = saturate(_SillyShow.w);
                float el = dir.y;
                float3 col;
                if (el > -0.02) {
                    col = Scene(dir, t, _Midnight);
                } else {
                    // dark lake: mirror the sky with a little ripple
                    float3 mdir = normalize(float3(dir.x + 0.012 * sin(dir.z * 55.0 + t * 1.1),
                                                   -dir.y,
                                                   dir.z + 0.012 * cos(dir.x * 63.0 + t * 0.9)));
                    float3 refl = Scene(mdir, t, _Midnight);
                    float depth = saturate(-el * 3.0);
                    float fres = lerp(0.62, 0.20, depth);
                    float3 water = lerp(float3(0.020, 0.030, 0.070), float3(0.004, 0.008, 0.022), depth);
                    col = water + refl * fres;
                }
                col *= _Exposure;
                col = col * vis + float3(1.0, 0.94, 0.82) * flash * 0.55;
                return fixed4(col, 1.0);
            }
            ENDCG
        }
    }
}
