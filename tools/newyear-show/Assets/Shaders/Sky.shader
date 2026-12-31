Shader "Blooded/NewYearSky" {
    Properties {
        _Exposure ("Exposure", Float) = 1.0
        _Midnight ("Midnight (show seconds)", Float) = 150
    }
    SubShader {
        // The dome is drawn last among the opaques and writes a depth just in front of the far plane (see vert).
        // That way the game's own skybox, which is drawn after the opaques and only where no depth was written, can no
        // longer paint over the sky, fireworks and lake, and the camera's far clip plane can no longer cut the dome away.
        Tags { "Queue"="Geometry+499" "RenderType"="Opaque" "IgnoreProjector"="True" }
        Cull Off
        ZWrite On
        ZTest LEqual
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
                // Pin the dome to the far plane: it never gets clipped by the camera's far distance and it only shows
                // where nothing nearer (players, items, the cards) was drawn.
                #if defined(UNITY_REVERSED_Z)
                o.pos.z = o.pos.w * 1.0e-5;
                #else
                o.pos.z = o.pos.w * (1.0 - 1.0e-5);
                #endif
                // While the show is not visible and not flashing (waiting for the start, after the end) draw nothing:
                // the dome now covers the game's own sky, so it must not stay on screen as a black ball.
                if (_SillyShow.y < 0.001 && _SillyShow.w < 0.001) o.pos = float4(2.0, 2.0, 2.0, 1.0);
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
            // kind: 0 peony, 1 willow (gold, long droop), 2 double ring, 3 crackle, 4 palm, 5 heart, 6 tilted ring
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
                float droop = (kind < 0.5 ? 0.05 : (kind < 1.5 ? 0.34 : (kind < 2.5 ? 0.10 : (kind < 3.5 ? 0.08 : (kind < 4.5 ? 0.22 : 0.04))))) * p * p;
                float3 q = normalize(dir + float3(0.0, droop, 0.0));
                float theta = acos(clamp(dot(q, center), -1.0, 1.0));
                float width = 0.020 + 0.075 * p;
                float fade = pow(saturate(1.0 - p), 1.6);
                float core = exp(-theta * theta / 0.004) * exp(-age * 7.0);
                float3 axis = normalize(cross(center, float3(0.0, 1.0, 0.13)));
                float3 side = cross(center, axis);
                float qa = dot(q, axis);
                float qs = dot(q, side);
                float phi = atan2(qs, qa);
                float fine = 0.5 + 0.5 * sin(phi * 91.0 - seed * 13.0);
                float glow = 0.0;
                float spark = 0.0;
                float3 tint = col;
                if (kind < 2.5) {
                    // peony, willow, double ring
                    float ring = exp(-pow((theta - reach) / width, 2.0));
                    float inner = exp(-pow((theta - reach * 0.56) / (width * 0.8), 2.0)) * (kind > 1.5 ? 1.0 : 0.0);
                    float rays = 0.45 + 0.55 * sin(phi * (33.0 + kind * 13.0) + seed * 21.0 + age * 1.5);
                    float shape = ring + inner * 0.8;
                    glow = shape * (0.35 + 0.65 * fine) * max(rays, 0.0) * fade;
                    spark = pow(fine, 6.0) * shape * fade;
                    if (kind > 0.5 && kind < 1.5) tint = lerp(col, float3(1.0, 0.78, 0.36), 0.6);
                } else if (kind < 3.5) {
                    // crackle: a thin shell that breaks into flickering white-gold sparks
                    float ring = exp(-pow((theta - reach) / (width * 0.8), 2.0));
                    float wide = exp(-pow((theta - reach * 0.94) / (width * 2.4), 2.0));
                    float cell = hash21(floor(float2(phi * 46.0, theta * 120.0)) + floor(age * 13.0) * 7.31 + seed);
                    float crack = step(0.87, cell) * saturate((p - 0.18) * 3.5);
                    glow = ring * (0.25 + 0.5 * fine) * fade * (1.0 - saturate((p - 0.25) * 2.5));
                    spark = wide * crack * fade * 2.4;
                    tint = lerp(col, float3(1.0, 0.86, 0.55), 0.5);
                } else if (kind < 4.5) {
                    // palm: eight heavy arms with bright tips
                    float arms = pow(abs(cos(phi * 4.0 + seed * 6.28)), 9.0);
                    float tip = exp(-pow((theta - reach) / (width * 1.3), 2.0));
                    float shaft = smoothstep(reach * 0.15, reach, theta) * (1.0 - smoothstep(reach, reach + width, theta));
                    glow = arms * (tip * 1.5 + shaft * 0.55) * fade;
                    spark = arms * tip * fade;
                    tint = lerp(col, float3(1.0, 0.8, 0.4), 0.5);
                } else if (kind < 5.5) {
                    // heart, drawn in the plane facing the viewer
                    float s = max(reach * 0.58, 0.01);
                    float u = qa / s;
                    float v = qs / s + 0.12;
                    float a = u * u + v * v - 1.0;
                    float f = a * a * a - u * u * v * v * v;
                    float gx = 6.0 * u * a * a - 2.0 * u * v * v * v;
                    float gy = 6.0 * v * a * a - 3.0 * u * u * v * v;
                    float dh = f / max(length(float2(gx, gy)), 0.7);
                    float ringLine = exp(-pow(dh / (0.06 + 0.10 * p), 2.0));
                    float fill = smoothstep(0.0, -0.7, f) * 0.10;
                    float tw = 0.55 + 0.45 * sin(u * 37.0 + v * 29.0 + age * 9.0);
                    glow = (ringLine * (0.55 + 0.45 * tw) + fill) * fade;
                    spark = ringLine * pow(tw, 4.0) * fade;
                    tint = lerp(float3(1.0, 0.28, 0.45), col, 0.25);
                } else {
                    // ring tilted by a random angle
                    float s = max(reach * 0.92, 0.01);
                    float ang = seed * 6.28;
                    float ca = cos(ang);
                    float sa = sin(ang);
                    float u = (qa * ca - qs * sa) / s;
                    float v = (qa * sa + qs * ca) / s;
                    float tilt = 0.38 + 0.4 * frac(seed * 3.7);
                    float rr = length(float2(u, v / tilt));
                    float ringLine = exp(-pow((rr - 1.0) / (0.075 + 0.11 * p), 2.0));
                    float tw = 0.5 + 0.5 * sin(atan2(v, u) * 24.0 + age * 6.0 + seed * 9.0);
                    glow = ringLine * (0.5 + 0.5 * tw) * fade;
                    spark = ringLine * pow(tw, 5.0) * fade;
                }
                float3 hot = float3(1.0, 0.96, 0.88);
                return tint * (glow * 1.15 + core * 1.6) + hot * (spark * 0.9 + core * 0.9);
            }

            float3 Volley(float3 dir, float t, float s0, float dt, float count, float idBase, float sizeBase, float wide, int need, float kinds) {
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
                    float kind = min(floor(hash11(id * 2.71 + 6.1) * kinds), kinds - 1.0);
                    sum += burst(dir, center, age, palette(h3 + id * 0.17), id * 1.37 + 0.5, size, kind);
                }
                return sum;
            }

            float Win(float t, float a, float b, float fin, float fout) {
                return smoothstep(a, a + fin, t) * (1.0 - smoothstep(b - fout, b, t));
            }

            // Ground fountains: nine sparkler plumes standing behind the skyline
            float3 Fountains(float3 dir, float t, float M) {
                float act = 0.30 * Win(t, 110.0, M - 10.5, 4.0, 1.0)
                          + 0.5 * Win(t, M - 10.0, M - 0.3, 2.5, 0.3)
                          + Win(t, M, M + 24.0, 0.2, 4.0)
                          + Win(t, M + 42.0, M + 57.0, 0.5, 3.0);
                float el = dir.y;
                if (act < 0.01 || el < -0.004 || el > 0.34) return float3(0.0, 0.0, 0.0);
                float az = atan2(dir.x, dir.z) + 3.14159265;
                const float SP = 0.6981317;
                float cell = floor(az / SP);
                float x = (az - (cell + 0.5) * SP) * sqrt(max(1.0 - el * el, 0.0));
                float y = max(el, 0.0);
                float spread = 0.012 + 0.50 * y;
                float cone = exp(-x * x / (spread * spread));
                if (cone < 0.02) return float3(0.0, 0.0, 0.0);
                float top = 0.30 * (0.7 + 0.3 * hash11(cell * 3.1));
                float h = saturate(1.0 - y / top);
                float2 g = float2(x * 240.0, (y - t * 0.34) * 240.0);
                float2 gc = floor(g);
                float hh = hash21(gc + cell * 17.0);
                float2 fr = frac(g) - 0.5;
                float dot1 = step(0.80, hh) * saturate(1.0 - length(fr) * 2.2);
                float tw = 0.6 + 0.4 * sin(t * 25.0 + hh * 80.0);
                float3 warm = lerp(float3(1.0, 0.72, 0.30), float3(1.0, 0.95, 0.80), hash11(cell * 5.3 + gc.x));
                float base = exp(-y * 60.0) * exp(-x * x / 0.0006);
                return warm * (dot1 * tw * h * h * 2.4 + cone * h * h * 0.16 + base * 1.2) * act;
            }

            // Distance helpers for the seven-segment "2027" written in the sky
            float Seg2(float2 p, float2 a, float2 b) {
                float2 ab = b - a;
                float h = saturate(dot(p - a, ab) / dot(ab, ab));
                return length(p - (a + ab * h));
            }

            float Digit2(float2 p) {
                float d = Seg2(p, float2(-1.0, 1.0), float2(1.0, 1.0));
                d = min(d, Seg2(p, float2(1.0, 1.0), float2(1.0, 0.0)));
                d = min(d, Seg2(p, float2(-1.0, 0.0), float2(1.0, 0.0)));
                d = min(d, Seg2(p, float2(-1.0, 0.0), float2(-1.0, -1.0)));
                return min(d, Seg2(p, float2(-1.0, -1.0), float2(1.0, -1.0)));
            }

            float Digit0(float2 p) {
                float d = Seg2(p, float2(-1.0, 1.0), float2(1.0, 1.0));
                d = min(d, Seg2(p, float2(1.0, 1.0), float2(1.0, -1.0)));
                d = min(d, Seg2(p, float2(1.0, -1.0), float2(-1.0, -1.0)));
                return min(d, Seg2(p, float2(-1.0, -1.0), float2(-1.0, 1.0)));
            }

            float Digit7(float2 p) {
                float d = Seg2(p, float2(-1.0, 1.0), float2(1.0, 1.0));
                return min(d, Seg2(p, float2(1.0, 1.0), float2(-0.35, -1.0)));
            }

            float3 Year2027(float3 dir, float t, float M) {
                float a = t - (M + 2.2);
                if (a < 0.0 || a > 8.5) return float3(0.0, 0.0, 0.0);
                const float EL = 0.95;
                float3 c = float3(0.0, sin(EL), cos(EL));
                float3 up = float3(0.0, cos(EL), -sin(EL));
                float d = dot(dir, c);
                if (d < 0.5) return float3(0.0, 0.0, 0.0);
                float2 p = float2(dir.x, dot(dir, up)) / d;
                float id = floor((p.x + 0.44) / 0.22);
                if (id < 0.0 || id > 3.0) return float3(0.0, 0.0, 0.0);
                float2 lp = float2((p.x - (-0.33 + id * 0.22)) / 0.075, p.y / 0.135);
                if (abs(lp.x) > 1.6 || abs(lp.y) > 1.6) return float3(0.0, 0.0, 0.0);
                float dist = (id < 0.5 || (id > 1.5 && id < 2.5)) ? Digit2(lp) : (id < 1.5 ? Digit0(lp) : Digit7(lp));
                float reveal = saturate((a / 1.6 - (p.x + 0.44) / 0.88) * 7.0);
                float life = saturate(a / 0.4) * (1.0 - smoothstep(6.0, 8.5, a));
                float tw = 0.7 + 0.3 * sin(t * 31.0 + p.x * 140.0 + p.y * 90.0);
                float ringLine = exp(-pow(dist / 0.10, 2.0)) * 1.4 + exp(-pow(dist / 0.32, 2.0)) * 0.25;
                float3 colr = lerp(float3(1.0, 0.76, 0.32), float3(1.0, 0.96, 0.85), exp(-pow(dist / 0.07, 2.0)));
                return colr * ringLine * tw * reveal * life;
            }

            // Letters of "BLOODED.AC" as line strokes in a [-1,1] cell (same style as the digits above)
            float Poly3(float2 p, float2 a, float2 b, float2 c) {
                return min(Seg2(p, a, b), Seg2(p, b, c));
            }

            float Letter(int idx, float2 p) {
                float d = 9.0;
                if (idx == 0) {          // B
                    d = Seg2(p, float2(-1.0, -1.0), float2(-1.0, 1.0));
                    d = min(d, Poly3(p, float2(-1.0, 1.0), float2(0.7, 1.0), float2(1.0, 0.6)));
                    d = min(d, Poly3(p, float2(1.0, 0.6), float2(1.0, 0.15), float2(0.7, 0.0)));
                    d = min(d, Seg2(p, float2(0.7, 0.0), float2(-1.0, 0.0)));
                    d = min(d, Poly3(p, float2(0.7, 0.0), float2(1.0, -0.15), float2(1.0, -0.6)));
                    d = min(d, Poly3(p, float2(1.0, -0.6), float2(0.7, -1.0), float2(-1.0, -1.0)));
                } else if (idx == 1) {   // L
                    d = Poly3(p, float2(-1.0, 1.0), float2(-1.0, -1.0), float2(1.0, -1.0));
                } else if (idx == 2 || idx == 3) {   // O
                    d = Digit0(p);
                } else if (idx == 4 || idx == 6) {   // D
                    d = Seg2(p, float2(-1.0, -1.0), float2(-1.0, 1.0));
                    d = min(d, Poly3(p, float2(-1.0, 1.0), float2(0.5, 1.0), float2(1.0, 0.5)));
                    d = min(d, Poly3(p, float2(1.0, 0.5), float2(1.0, -0.5), float2(0.5, -1.0)));
                    d = min(d, Seg2(p, float2(0.5, -1.0), float2(-1.0, -1.0)));
                } else if (idx == 5) {   // E
                    d = Poly3(p, float2(1.0, 1.0), float2(-1.0, 1.0), float2(-1.0, -1.0));
                    d = min(d, Seg2(p, float2(-1.0, -1.0), float2(1.0, -1.0)));
                    d = min(d, Seg2(p, float2(-1.0, 0.0), float2(0.6, 0.0)));
                } else if (idx == 7) {   // .
                    d = Seg2(p, float2(0.0, -1.0), float2(0.0, -0.92));
                } else if (idx == 8) {   // A
                    d = Poly3(p, float2(-1.0, -1.0), float2(0.0, 1.0), float2(1.0, -1.0));
                    d = min(d, Seg2(p, float2(-0.5, -0.2), float2(0.5, -0.2)));
                } else {                 // C
                    d = Poly3(p, float2(1.0, 0.7), float2(0.6, 1.0), float2(-0.6, 1.0));
                    d = min(d, Poly3(p, float2(-0.6, 1.0), float2(-1.0, 0.6), float2(-1.0, -0.6)));
                    d = min(d, Poly3(p, float2(-1.0, -0.6), float2(-0.6, -1.0), float2(0.6, -1.0)));
                    d = min(d, Seg2(p, float2(0.6, -1.0), float2(1.0, -0.7)));
                }
                return d;
            }

            // "BLOODED.AC" written in the sky, wiped in from the left in red-gold. start = show second it begins.
            float3 BloodedWrite(float3 dir, float t, float start) {
                float a = t - start;
                if (a < 0.0 || a > 8.5) return float3(0.0, 0.0, 0.0);
                const float EL = 0.95;
                float3 c = float3(0.0, sin(EL), cos(EL));
                float3 up = float3(0.0, cos(EL), -sin(EL));
                float d = dot(dir, c);
                if (d < 0.5) return float3(0.0, 0.0, 0.0);
                float2 p = float2(dir.x, dot(dir, up)) / d;
                float id = floor((p.x + 0.65) / 0.13);
                if (id < 0.0 || id > 9.0) return float3(0.0, 0.0, 0.0);
                float2 lp = float2((p.x - (-0.585 + id * 0.13)) / 0.045, p.y / 0.085);
                if (abs(lp.x) > 1.6 || abs(lp.y) > 1.6) return float3(0.0, 0.0, 0.0);
                float dist = Letter((int)id, lp);
                float reveal = saturate((a / 2.2 - (p.x + 0.65) / 1.3) * 7.0);
                float life = saturate(a / 0.4) * (1.0 - smoothstep(6.5, 8.5, a));
                float tw = 0.7 + 0.3 * sin(t * 29.0 + p.x * 150.0 + p.y * 100.0);
                float ringLine = exp(-pow(dist / 0.10, 2.0)) * 1.4 + exp(-pow(dist / 0.32, 2.0)) * 0.25;
                float3 colr = lerp(float3(1.0, 0.22, 0.30), float3(1.0, 0.92, 0.80), exp(-pow(dist / 0.07, 2.0)));
                return colr * ringLine * tw * reveal * life;
            }

            // Aurora: slow green-to-violet curtains while we wait, gone by the countdown
            float3 Aurora(float3 dir, float t, float M) {
                float act = Win(t, 18.0, M - 4.0, 8.0, 3.0);
                if (act < 0.01 || dir.y < 0.06 || dir.y > 0.9) return float3(0.0, 0.0, 0.0);
                float az = atan2(dir.x, dir.z);
                float base = 0.30 + 0.12 * sin(az * 3.0 + t * 0.15) + 0.05 * sin(az * 7.0 - t * 0.22);
                float dd = dir.y - base;
                float curtain = smoothstep(-0.05, 0.0, dd) * exp(-max(dd, 0.0) * 6.0);
                float rays = 0.55 + 0.45 * sin(az * 60.0 + sin(az * 9.0 + t * 0.4) * 3.0 + t * 0.3);
                float mask = 0.35 + 0.65 * (0.5 + 0.5 * sin(az * 1.5 + t * 0.05 + 1.0));
                float3 colr = lerp(float3(0.10, 1.0, 0.50), float3(0.55, 0.25, 0.95), saturate(dd * 3.0));
                return colr * curtain * rays * mask * 0.20 * act;
            }

            // Shooting stars: two staggered slots, a streak every few seconds while we wait
            float3 ShootingStars(float3 dir, float t, float M) {
                float act = Win(t, 10.0, M - 9.0, 3.0, 2.0);
                if (act < 0.01 || dir.y < 0.12) return float3(0.0, 0.0, 0.0);
                float3 sum = float3(0.0, 0.0, 0.0);
                for (int j = 0; j < 2; j++) {
                    float period = 5.5;
                    float ph = t / period + float(j) * 0.5;
                    float k = floor(ph);
                    float age = frac(ph) * period;
                    if (age > 1.3) continue;
                    float id = k * 2.0 + float(j) + 1000.0;
                    float az = hash11(id * 3.7 + 1.3) * 6.2831853;
                    float el = 0.45 + hash11(id * 5.1 + 2.9) * 0.7;
                    float3 c = normalize(float3(cos(el) * sin(az), sin(el), cos(el) * cos(az)));
                    float ang = hash11(id * 1.7 + 8.1) * 6.2831853;
                    float3 up = float3(0.0, 1.0, 0.0);
                    float3 e1 = normalize(cross(up, c));
                    float3 e2 = cross(c, e1);
                    float3 tdir = e1 * cos(ang) + e2 * sin(ang);
                    float3 head = normalize(c + tdir * (age * 0.55));
                    float3 tail = normalize(c + tdir * (max(age - 0.22, 0.0) * 0.55));
                    float3 ab = head - tail;
                    float len2 = max(dot(ab, ab), 1e-6);
                    float h = saturate(dot(dir - tail, ab) / len2);
                    float d = length(dir - tail - ab * h);
                    float fade = smoothstep(0.0, 0.08, age) * (1.0 - smoothstep(0.9, 1.3, age));
                    float streak = exp(-pow(d / 0.0032, 2.0)) * (0.25 + 0.75 * h) * fade;
                    sum += float3(0.85, 0.92, 1.0) * streak * 1.6;
                }
                return sum * act;
            }

            // The wait builds up in four phases. They never overlap, so one Volley call with picked parameters
            // serves all of them (keeps the shader small). Keep in sync with VOLLEYS in gen_music.py.
            float3 PreVolley(float3 dir, float t) {
                if (t < 7.0 - 0.75 || t > 142.0) return float3(0.0, 0.0, 0.0);
                if (t < 68.25) return Volley(dir, t, 7.0, 4.5, 14.0, 100.0, 0.30, 3.6, 2, 4.0);
                if (t < 109.25) return Volley(dir, t, 69.0, 2.5, 16.0, 700.0, 0.34, 4.2, 3, 5.0);
                if (t < 130.75) return Volley(dir, t, 110.0, 1.2, 16.0, 800.0, 0.38, 5.0, 5, 6.0);
                return Volley(dir, t, 131.5, 0.6, 12.0, 900.0, 0.40, 5.6, 8, 7.0);
            }

            float3 Fireworks(float3 dir, float t, float M) {
                float3 fw = float3(0.0, 0.0, 0.0);
                // the wait builds up: calm bursts, then more often, then a steady rise, then "get ready"
                fw += PreVolley(dir, t);
                // the last ten seconds speed up
                fw += Volley(dir, t, M - 10.0, 0.9, 11.0, 200.0, 0.38, 4.2, 5, 5.0);
                // midnight volley
                fw += Volley(dir, t, M, 0.28, 26.0, 300.0, 0.74, 5.4, 14, 7.0);
                // celebration
                fw += Volley(dir, t, M + 8.0, 0.9, 42.0, 400.0, 0.48, 4.6, 5, 7.0);
                // grand finale
                fw += Volley(dir, t, M + 42.0, 0.18, 52.0, 500.0, 0.56, 6.28, 14, 7.0);
                // gentle outro
                fw += Volley(dir, t, M + 55.0, 2.4, 6.0, 600.0, 0.40, 4.0, 3, 3.0);
                fw += Fountains(dir, t, M);
                fw += ShootingStars(dir, t, M);
                fw += Aurora(dir, t, M);
                // after 2027 has faded (above the best-of slides), and again over the finale
                fw += BloodedWrite(dir, t, t < M + 30.0 ? M + 11.5 : M + 43.5);
                fw += Year2027(dir, t, M);
                return fw;
            }

            // Sky lanterns rising after midnight: two columns-and-rows layers, one lookup each
            float3 Lanterns(float3 dir, float t, float M) {
                float act = max(0.55 * Win(t, 30.0, M - 8.0, 10.0, 3.0), Win(t, M + 4.0, M + 62.0, 8.0, 4.0));
                float y = dir.y;
                if (act < 0.01 || y < 0.0 || y > 1.0) return float3(0.0, 0.0, 0.0);
                float az = atan2(dir.x, dir.z) + 3.14159265;
                float3 sum = float3(0.0, 0.0, 0.0);
                for (int L = 0; L < 2; L++) {
                    float N = 22.0 + float(L) * 14.0;
                    float P = 0.62 + float(L) * 0.18;
                    float speed = 0.030 + float(L) * 0.014;
                    float u = az / 6.2831853 * N;
                    float col = floor(u);
                    float h0 = hash11(col * 1.37 + float(L) * 41.0);
                    float yy = y / P - t * speed / P + h0;
                    float row = floor(yy);
                    float hh = hash21(float2(col, row) + float(L) * 13.0);
                    float cw = 6.2831853 / N;
                    float px = ((frac(u) - 0.5) * cw) - (hh - 0.5) * cw * 0.45 + sin(t * 0.7 + hh * 30.0) * 0.004;
                    float py = (frac(yy) - 0.5) * P - (hh - 0.5) * P * 0.40;
                    float r2 = px * px * 1.0 + py * py * 1.9;
                    float rad = 0.010 + 0.004 * hh;
                    float flick = 0.8 + 0.2 * sin(t * 6.0 + hh * 50.0);
                    float lan = (exp(-r2 / (rad * rad)) * 1.5 + exp(-r2 / (rad * rad * 14.0)) * 0.22) * step(0.5, hh) * flick;
                    sum += float3(1.0, 0.55, 0.20) * lan;
                }
                return sum * act * smoothstep(0.02, 0.18, y) * (1.0 - smoothstep(0.7, 1.0, y));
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
                col += Lanterns(dir, t, M);
                return Skyline(dir, col);
            }

            fixed4 frag (v2f i) : SV_Target {
                float3 dir = normalize(i.dir);
                float t = _SillyShow.x;
                float vis = saturate(_SillyShow.y);
                float flash = saturate(_SillyShow.w);
                float el = dir.y;
                // Sky and lake share one Scene call (a second copy would double the shader): below the
                // horizon we look at the mirrored, rippled sky instead. In the finale the reflections are
                // brighter and ripple more.
                float fin = Win(t, _Midnight + 40.0, _Midnight + 58.0, 1.0, 3.0);
                float rip = 0.012 * (1.0 + 1.5 * fin);
                float3 sdir = dir;
                if (el <= -0.02) {
                    sdir = normalize(float3(dir.x + rip * sin(dir.z * 55.0 + t * 1.1),
                                            -dir.y,
                                            dir.z + rip * cos(dir.x * 63.0 + t * 0.9)));
                }
                float3 col = Scene(sdir, t, _Midnight);
                if (el <= -0.02) {
                    float depth = saturate(-el * 3.0);
                    float fres = lerp(0.62, 0.20, depth) * (1.0 + 0.8 * fin);
                    float3 water = lerp(float3(0.020, 0.030, 0.070), float3(0.004, 0.008, 0.022), depth);
                    col = water + col * fres + float3(1.0, 0.6, 0.3) * exp(-depth * 6.0) * fin * 0.04;
                }
                col *= _Exposure;
                // Midnight: a quick warm flash and two shockwave rings expanding from the front of the sky
                float m = t - _Midnight;
                if (m > 0.0 && m < 2.6) {
                    float3 c0 = normalize(float3(0.0, 0.55, 1.0));
                    float ang = acos(clamp(dot(dir, c0), -1.0, 1.0));
                    float r1 = m * 1.5;
                    float r2 = max(m - 0.22, 0.0) * 1.5;
                    float life = 1.0 - saturate(m / 2.4);
                    float ring = exp(-pow((ang - r1) / 0.06, 2.0)) + 0.6 * step(0.0, m - 0.22) * exp(-pow((ang - r2) / 0.05, 2.0));
                    float side = el > -0.02 ? 1.0 : 0.35;
                    col += float3(1.0, 0.82, 0.55) * ring * life * 1.3 * side;
                    col += float3(1.0, 0.92, 0.75) * exp(-m * 9.0) * 0.55;
                }
                // Edit flashes on the beat: every cut of the best-of slides (2 s, then 1 s) and every beat of the finale
                float since = -1.0;
                float amp = 0.0;
                float s1 = t - (_Midnight + 10.0);
                if (s1 >= 0.0 && s1 < 16.0) { since = fmod(s1, 2.0); amp = 0.22; }
                else if (s1 >= 16.0 && s1 < 24.0) { since = fmod(s1, 1.0); amp = 0.16; }
                float s2 = t - (_Midnight + 42.0);
                if (s2 >= 0.0 && s2 < 12.0) { since = fmod(s2, 0.5); amp = 0.10; }
                if (since >= 0.0) col += float3(1.0, 0.88, 0.72) * exp(-since * 10.0) * amp;
                col = col * vis + float3(1.0, 0.94, 0.82) * flash * 0.55;
                // _SillyShow.z is 1 in a linear colour space: the colours above are authored as display colours
                if (_SillyShow.z > 0.5) col = GammaToLinearSpace(max(col, 0.0));
                return fixed4(col, 1.0);
            }
            ENDCG
        }
    }
}
