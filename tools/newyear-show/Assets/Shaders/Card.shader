Shader "Blooded/NewYearCard" {
    Properties {
        _MainTex ("Texture", 2D) = "white" {}
        _Tint ("Tint", Color) = (1, 1, 1, 1)
        _Start ("Start", Float) = 0
        _End ("End", Float) = 999
        _FadeIn ("Fade In", Float) = 0.55
        _FadeOut ("Fade Out", Float) = 0.5
        _Rise ("Rise", Float) = 0.10
        _Bob ("Bob", Float) = 0.008
        _Punch ("Punch (edit cut: overshoot, shake, flash; sign = shake direction)", Float) = 0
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
            float4 _MainTex_ST;
            float4 _Tint;
            float4 _SillyShow;
            float _Start, _End, _FadeIn, _FadeOut, _Rise, _Bob, _Punch;

            struct appdata {
                float4 vertex : POSITION;
                float2 uv : TEXCOORD0;
            };

            struct v2f {
                float4 pos : SV_POSITION;
                float2 uv : TEXCOORD0;
                float alpha : TEXCOORD1;
                float hit : TEXCOORD2;
            };

            v2f vert (appdata v) {
                v2f o;
                float t = _SillyShow.x;
                float fadeIn = max(_FadeIn, 0.001);
                float fadeOut = max(_FadeOut, 0.001);
                float a = saturate((t - _Start) / fadeIn);
                a = a * a * (3.0 - 2.0 * a);
                float b = saturate((t - (_End - fadeOut)) / fadeOut);
                a *= 1.0 - b * b * (3.0 - 2.0 * b);
                float4 vp = v.vertex;
                float pop = 0.88 + 0.12 * a + 0.025 * sin(a * 3.14159);
                // edit-style cut: slam in 18% too big, settle in a quarter of a second with a small shake
                float age = max(t - _Start, 0.0);
                float kick = exp(-age * 12.0) * step(_Start, t);
                pop *= 1.0 + abs(_Punch) * 0.18 * kick;
                vp.xy *= pop;
                float ang = sign(_Punch) * abs(_Punch) * 0.05 * kick * sin(age * 55.0);
                float sa = sin(ang);
                float ca = cos(ang);
                vp.xy = float2(vp.x * ca - vp.y * sa, vp.x * sa + vp.y * ca);
                o.hit = abs(_Punch) * exp(-age * 14.0) * step(_Start, t);
                vp.y += (1.0 - a) * (-_Rise) + sin(t * 0.9 + _Start * 1.7) * _Bob;
                o.pos = UnityObjectToClipPos(vp);
                o.uv = TRANSFORM_TEX(v.uv, _MainTex);
                o.alpha = a * saturate(_SillyShow.y) + 0.0;
                return o;
            }

            fixed4 frag (v2f i) : SV_Target {
                fixed4 c = tex2D(_MainTex, i.uv) * _Tint;
                c.rgb *= 1.0 + _SillyShow.w * 0.6 + i.hit * 0.9;
                c.a *= i.alpha;
                return c;
            }
            ENDCG
        }
    }
}
