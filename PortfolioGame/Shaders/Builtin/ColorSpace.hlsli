// 色の値の空間を直す関数。
// 光の計算は、明るさに比例するリニアの値で行う。作る時に決めた色（材質の色・ライトの色・頂点色）は、
// 画面で見た通りのsRGBの値で持っているので、使う前にリニアへ直す。画像は読み込み時にsRGBの形式にしてあり、GPUが直す。
// 最後のsRGBへの戻しは、トーンマップ（Renderer::ResolveScene）が行う。
#ifndef COLOR_SPACE_HLSLI
#define COLOR_SPACE_HLSLI

float3 SrgbToLinear(float3 color)
{
    float3 low = color / 12.92f;
    float3 high = pow((max(color, 0.0f) + 0.055f) / 1.055f, 2.4f);
    return color <= 0.04045f ? low : high;
}

float4 SrgbToLinear(float4 color)
{
    return float4(SrgbToLinear(color.rgb), color.a);
}

#endif
