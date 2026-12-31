Shader "Blooded/NewYearConfetti" {
    Properties {
        _Midnight ("Midnight (show seconds)", Float) = 150
        _Stop ("Stop (show seconds)", Float) = 212
    }
    SubShader {
        Tags { "Queue"="Transparent+20" "RenderType"="Transparent" "IgnoreProjector"="True" "ForceNoShadowCasting"="True" }
        Blend SrcAlpha OneMinusSrcAlpha
        ZWrite Off
        Cull Off
        Pass {
            CGPROGRAM
            #pragma vertex vert
            #pragma fragment frag
            #pragma target 3.0
            #include "UnityCG.cginc"

            float4 _SillyShow;
            float _Midnight;
            float _Stop;

            struct v2f {
                float4 pos : SV_POSITION;
                float3 dir : TEXCOORD0;
            };

            v2f vert (appdata_base v) {
                v2f o;
                o.pos = UnityObjectToClipPos(v.vertex);
                o.dir = v.vertex.xyz;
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

            float3 Hue(float h) {
                float3 c = abs(frac(h + float3(0.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0;
                return lerp(float3(1.0, 1.0, 1.0), saturate(c), 0.82);
            }

            // One layer of falling pieces. The sky is cut into N columns; inside each column pieces repeat
            // every P radians of height and fall with the show clock. Every piece stays inside its own
            // cell, so one lookup is enough. ribbon > 0.5 makes long wavy streamers instead of confetti.
            float4 Layer(float az, float el, float t, float N, float P, float speed, float size, float ribbon, float seed) {
                float u = az / 6.2831853 * N;
                float col = floor(u);
                float h0 = hash11(col * 1.713 + seed);
                float yy = el / P + t * speed / P + h0;
                float row = floor(yy);
                float hh = hash21(float2(col, row) + seed * 3.7);
                float cw = 6.2831853 / N;
                float sway = sin(t * (0.9 + hh * 1.6) + hh * 40.0) * cw * 0.12;
                float px = (frac(u) - 0.5) * cw - (hh - 0.5) * cw * 0.50 - sway;
                float py = (frac(yy) - 0.5) * P - (frac(hh * 7.0) - 0.5) * P * 0.45;
                float spin = t * (2.0 + hh * 5.0) + hh * 30.0;
                float2 q = float2(px, py);
                float a;
                if (ribbon > 0.5) {
                    float wave = sin(py * 85.0 + t * 3.0 + hh * 20.0) * size * 0.9;
                    float dx = abs(px - wave) / (size * 0.28);
                    float dy = abs(py) / (size * 3.6);
                    a = step(dx, 1.0) * step(dy, 1.0);
                } else {
                    float flip = cos(spin);
                    float c = cos(spin * 0.7);
                    float s = sin(spin * 0.7);
                    float2 r = float2(q.x * c - q.y * s, q.x * s + q.y * c);
                    float dx = abs(r.x) / size;
                    float dy = abs(r.y) / (size * 0.55 * max(abs(flip), 0.12));
                    a = step(dx, 1.0) * step(dy, 1.0);
                }
                float shade = 0.65 + 0.35 * abs(cos(spin));
                return float4(Hue(frac(hh * 3.17 + seed)) * shade, a);
            }

            fixed4 frag (v2f i) : SV_Target {
                float t = _SillyShow.x;
                float vis = saturate(_SillyShow.y);
                float k = t - _Midnight;
                float act = saturate(k / 1.2) * (1.0 - saturate((t - _Stop + 4.0) / 4.0));
                if (act <= 0.001 || vis <= 0.001) return fixed4(0.0, 0.0, 0.0, 0.0);
                float3 dir = normalize(i.dir);
                float az = atan2(dir.x, dir.z) + 3.14159265;
                float el = atan2(dir.y, length(dir.xz));
                // pieces vanish as they land near the ground and thin out straight overhead
                float ground = smoothstep(-0.95, -0.55, el);
                float top = 1.0 - smoothstep(1.25, 1.5, el);
                float mask = ground * top * act;
                if (mask <= 0.001) return fixed4(0.0, 0.0, 0.0, 0.0);
                float4 a = Layer(az, el, k, 64.0, 0.34, 0.14, 0.0125, 0.0, 1.0);
                float4 b = Layer(az, el, k, 92.0, 0.27, 0.18, 0.0085, 0.0, 7.0);
                float4 c = Layer(az, el, k, 40.0, 0.55, 0.10, 0.0030, 1.0, 13.0);
                float4 best = a;
                if (b.a > best.a) best = b;
                if (c.a > best.a) best = c;
                float alpha = best.a * mask * vis;
                float3 rgb = best.rgb;
                // _SillyShow.z is 1 in a linear colour space: the colours above are authored as display colours
                if (_SillyShow.z > 0.5) rgb = GammaToLinearSpace(max(rgb, 0.0));
                return fixed4(rgb, alpha * 0.96);
            }
            ENDCG
        }
    }
}
