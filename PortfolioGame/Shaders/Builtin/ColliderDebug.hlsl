#include "ColorSpace.hlsli"

// DebugRendererがWorld座標の頂点を作るため、CameraのView・Projectionだけを受け取る。
cbuffer ViewBuffer : register(b1)
{
    matrix ViewMatrix;
}

cbuffer ProjectionBuffer : register(b2)
{
    matrix ProjectionMatrix;
}

struct VSInput
{
	// CPU側DebugVertexのPosition・Colorと同じ入力形式。
    float3 Position : POSITION;
    float4 Color : COLOR;
};

struct VSOutput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;

    // Colliderの頂点はすでにワールド座標なので、ビュー・射影変換だけを行う。
    float4 position = mul(float4(input.Position, 1.0f), ViewMatrix);
    output.Position = mul(position, ProjectionMatrix);

    // 深度を最前面へ固定し、後から描かれる3Dモデルにも線が隠れないようにする。
    output.Position.z = 0.0f;
    output.Color = input.Color;
    return output;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
	// ライトやTextureを使わず、CPU側で指定した確認色を出力する（HDRの画像へ書くので、sRGBの色をリニアへ直す）。
    return SrgbToLinear(input.Color);
}
