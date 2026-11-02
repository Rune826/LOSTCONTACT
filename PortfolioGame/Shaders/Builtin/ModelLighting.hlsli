// Rendererがb4へ設定する平行光源。C++側のLIGHT構造体と同じ並びで宣言する。
cbuffer LightBuffer : register(b4)
{
    bool LightEnable;
    bool3 LightDummy;
    float4 LightDirection;
    float4 LightDiffuse;
    float4 LightAmbient;
}

// 面の向きで明暗を付ける。無効時は素材色をそのまま返し、Unlitと同じ見た目に戻す。
// 自己発光や演出の縁は光の影響を受けないよう、呼び出し側でこの後に足す。
float3 ApplyDirectionalLight(float3 color, float3 worldNormal)
{
    if (!LightEnable)
    {
        return color;
    }

    float3 toLight = -normalize(LightDirection.xyz);
    float diffuse = saturate(dot(normalize(worldNormal), toLight));
    return color * (LightAmbient.rgb + LightDiffuse.rgb * diffuse);
}
