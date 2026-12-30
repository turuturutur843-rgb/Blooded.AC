Shader "Blooded/NewYearSky" {
    Properties {
        _Exposure ("Exposure", Float) = 1.0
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

            float3 burst(float3 dir, float3 center, float start, float3 col, float seed, float size, float t) {
                float age = t - start;
                float life = 2.5;
                if (age < 0.0 || age > life) return float3(0.0, 0.0, 0.0);
                float p = age / life;
                float theta = acos(clamp(dot(dir, center), -1.0, 1.0));
                float radius = size * (0.40 * (1.0 - exp(-age * 2.7)) + 0.05 * p);
                float width = 0.03 + 0.10 * p;
                float ring = exp(-pow((theta - radius) / width, 2.0));
                float fade = pow(saturate(1.0 - p), 1.5);
                float core = exp(-theta * theta / 0.004) * exp(-age * 7.0);
                float3 axis = normalize(cross(center, float3(0.0, 1.0, 0.13)));
                float3 side = normalize(cross(center, axis));
                float phi = atan2(dot(dir, side), dot(dir, axis));
                float sparks = 0.45 + 0.55 * sin(phi * 39.0 + seed * 21.0 + age * 2.0);
                float fine = 0.5 + 0.5 * sin(phi * 91.0 - seed * 13.0);
                float glow = ring * (0.35 + 0.65 * fine) * max(sparks, 0.0) * fade;
                float spark = pow(fine, 6.0) * ring * fade;
                return col * (glow * 1.15 + core * 1.6) + float3(1.0, 0.96, 0.88) * (spark * 0.9 + core * 0.9);
            }

            float3 Firework(float3 dir, float t, int i, float start, float sizeBase) {
                float h1 = hash11(float(i) * 7.13 + 3.71);
                float h2 = hash11(float(i) * 3.31 + 1.97);
                float h3 = hash11(float(i) * 5.77 + 9.13);
                float az = h1 * 6.28318;
                float el = 0.30 + h2 * 0.95;
                float3 center = normalize(float3(cos(el) * sin(az), sin(el), cos(el) * cos(az)));
                float size = sizeBase * (0.7 + 0.6 * h3);
                return burst(dir, center, start, palette(h3 + float(i) * 0.17), float(i) * 1.37 + 0.5, size, t);
            }

            fixed4 frag (v2f i) : SV_Target {
                float3 dir = normalize(i.dir);
                float t = _SillyShow.x;
                float vis = saturate(_SillyShow.y);
                float flash = saturate(_SillyShow.w);

                float el = dir.y;
                float az = atan2(dir.x, dir.z);

                float3 top = float3(0.012, 0.022, 0.075);
                float3 mid = float3(0.055, 0.045, 0.14);
                float3 low = float3(0.22, 0.09, 0.17);
                float3 col = lerp(mid, top, saturate(el * 1.4));
                col = lerp(col, low, saturate(1.0 - abs(el) * 3.2) * 0.85);

                float horizon = exp(-abs(el) * 7.5);
                col += float3(0.55, 0.24, 0.12) * horizon * (0.35 + 0.25 * (0.5 + 0.5 * sin(t * 0.7)));

                // Stars
                float2 sp = float2(az * 30.0, el * 30.0);
                float2 cell = floor(sp);
                float2 f = frac(sp) - 0.5;
                float hs = hash21(cell);
                float2 off = float2(hash21(cell + 1.3), hash21(cell + 5.7)) - 0.5;
                float star = step(0.80, hs) * saturate(1.0 - length(f - off * 0.7) * 7.0);
                star *= 0.55 + 0.45 * sin(t * 1.8 + hs * 47.0);
                float starAmt = saturate(el * 2.2) * (1.0 - horizon * 0.6);
                col += float3(0.9, 0.93, 1.0) * star * starAmt * 1.25;
                // Fine star dust
                float2 sp2 = float2(az * 90.0, el * 90.0);
                float hs2 = hash21(floor(sp2));
                col += float3(0.75, 0.8, 1.0) * step(0.965, hs2) * saturate(el * 2.0) * 0.8;

                // Fireworks
                float3 fw = float3(0.0, 0.0, 0.0);
                // Midnight volley
                for (int k = 0; k < 8; k++) fw += Firework(dir, t, 100 + k, 13.0 + float(k) * 0.42, 0.62);
                // Celebration bursts
                for (int k2 = 0; k2 < 30; k2++) fw += Firework(dir, t, 200 + k2, 17.0 + float(k2) * 2.2, 0.42);
                // Finale build
                for (int k3 = 0; k3 < 8; k3++) fw += Firework(dir, t, 300 + k3, 81.2 + float(k3) * 1.15, 0.48);
                // Big new year volley
                for (int k4 = 0; k4 < 12; k4++) fw += Firework(dir, t, 400 + k4, 93.0 + float(k4) * 0.5, 0.70);
                // Outro
                for (int k5 = 0; k5 < 8; k5++) fw += Firework(dir, t, 500 + k5, 101.0 + float(k5) * 3.4, 0.50);

                // Soft fade of fireworks below horizon
                fw *= saturate(el * 18.0 + 0.35);
                col += fw;

                // City skyline near horizon
                float sector = az / 0.085;
                float bid = floor(sector);
                float within = frac(sector);
                float bh = 0.035 + hash11(bid * 1.73 + 4.2) * 0.085;
                float band = el + 0.03;
                if (band < bh && band > -0.06) {
                    float inside = step(0.08, within) * step(within, 0.92);
                    float3 wall = float3(0.008, 0.011, 0.028);
                    float wx = frac(within * 8.0);
                    float wy = frac(band * 260.0);
                    float wid = floor(within * 8.0);
                    float widy = floor(band * 260.0);
                    float wh = hash21(float2(bid * 17.0 + wid, widy * 3.1 + bid));
                    float win = step(0.22, wx) * step(wx, 0.72) * step(0.28, wy) * step(wy, 0.78) * step(0.62, wh);
                    float3 warm = lerp(float3(1.0, 0.68, 0.30), float3(1.0, 0.86, 0.55), hash21(float2(bid, widy)));
                    float3 bcol = wall + warm * win * 0.85;
                    col = lerp(col, bcol, inside);
                }

                col *= _Exposure;
                col = col * vis + float3(1.0, 0.94, 0.82) * flash * 0.55;
                return fixed4(col, 1.0);
            }
            ENDCG
        }
    }
}
