Shader "Blooded/NewYearClock" {
    Properties {
        _MainTex ("Digit atlas (6 x 2: 0-9 and colon)", 2D) = "white" {}
        _Tint ("Tint", Color) = (1, 0.9, 0.6, 1)
        _Midnight ("Midnight (show seconds)", Float) = 150
        _Start ("Start", Float) = 0.3
        _Hold ("Stay after midnight", Float) = 1.0
    }
    SubShader {
        Tags { "Queue"="Transparent" "RenderType"="Transparent" "IgnoreProjector"="True" "ForceNoShadowCasting"="True" }
        Blend SrcAlpha OneMinusSrcAlpha
        ZWrite Off
        Cull Off
        Pass {
            CGPROGRAM
            #pragma vertex vert
            #pragma fragment frag
            #pragma target 3.0
            #include "UnityCG.cginc"

            sampler2D _MainTex;
            float4 _Tint;
            float4 _SillyShow;
            float _Midnight, _Start, _Hold;

            struct appdata {
                float4 vertex : POSITION;
                float2 uv : TEXCOORD0;
            };

            struct v2f {
                float4 pos : SV_POSITION;
                float2 uv : TEXCOORD0;
                float alpha : TEXCOORD1;
            };

            v2f vert (appdata v) {
                v2f o;
                float t = _SillyShow.x;
                float a = saturate((t - _Start) / 0.9);
                a = a * a * (3.0 - 2.0 * a);
                float gone = saturate((t - (_Midnight + _Hold)) / 1.4);
                a *= 1.0 - gone * gone * (3.0 - 2.0 * gone);
                float4 vp = v.vertex;
                vp.y += (1.0 - a) * -0.12;
                o.pos = UnityObjectToClipPos(vp);
                o.uv = v.uv;
                o.alpha = a * saturate(_SillyShow.y);
                return o;
            }

            fixed4 frag (v2f i) : SV_Target {
                float t = _SillyShow.x;
                float remaining = max(0.0, _Midnight - t);
                float whole = ceil(remaining - 0.0001);
                float minutes = min(floor(whole / 60.0), 99.0);
                float seconds = whole - floor(whole / 60.0) * 60.0;

                float x = clamp(i.uv.x, 0.0, 0.9999) * 5.0;
                float slot = floor(x);
                float lx = x - slot;
                float glyph = 10.0;
                if (slot < 0.5) glyph = floor(minutes / 10.0);
                else if (slot < 1.5) glyph = minutes - floor(minutes / 10.0) * 10.0;
                else if (slot > 3.5) glyph = seconds - floor(seconds / 10.0) * 10.0;
                else if (slot > 2.5) glyph = floor(seconds / 10.0);

                float row = floor(glyph / 6.0);
                float col = glyph - row * 6.0;
                float u = (col + 0.05 + 0.90 * lx) / 6.0;
                float v = 1.0 - (row + (1.0 - i.uv.y)) * 0.5;
                fixed4 c = tex2Dlod(_MainTex, float4(u, v, 0.0, 0.4));

                // warm gold, turning hot in the last ten seconds
                float urgent = saturate((12.0 - remaining) / 4.0) * step(0.0001, remaining);
                float beat = exp(-frac(remaining) * 5.0);
                float3 gold = float3(1.0, 0.88, 0.55);
                float3 hot = float3(1.0, 0.45, 0.30);
                float3 tone = lerp(gold, hot, urgent) * (1.0 + 0.45 * beat * urgent);
                float after = step(_Midnight, t);
                tone = lerp(tone, float3(1.0, 1.0, 0.92), after);

                // the colon blinks until midnight
                float blink = (slot > 1.5 && slot < 2.5) ? lerp(1.0, 0.25, step(0.5, frac(t)) * (1.0 - after)) : 1.0;
                c.rgb *= tone * _Tint.rgb;
                c.a *= i.alpha * blink;
                return c;
            }
            ENDCG
        }
    }
}
