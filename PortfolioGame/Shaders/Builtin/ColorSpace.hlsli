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

// HDRの画像へ書く色を、決めた上限までに収める。
// 鏡に近い面へ明るい照明が写ると、1画素だけが何千・何万という値になる事がある。画面に出る分は、トーンマップが白へ収めるので
// 見た目は変わらないが、反射のプローブは撮った画素を平均して環境光にするので、その1画素だけで部屋全体が明るくなる。
// 上限は、露出が一番小さい時（0.05）でもトーンマップの白の点（11.2）を超える値にしてあり、画面に出る色は変えない。
// 数でない値（NaN）は0になる（maxは、片方が数でない時にもう片方を返す）。
#define HDR_OUTPUT_MAX 256.0f
float3 ClampHdr(float3 color)
{
    return min(max(color, 0.0f), HDR_OUTPUT_MAX);
}

#endif
