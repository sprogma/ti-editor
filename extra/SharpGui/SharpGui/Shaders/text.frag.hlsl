Texture2D<float4> atlasTex : register(t0, space2);
SamplerState atlasSampler  : register(s0, space2);

cbuffer ColorUBO : register(b0, space3)
{
    float4 color; // xyz = float3(sin(t), cos(t), 0.5)
};

struct PSInput
{
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
};

float4 main(PSInput input) : SV_Target0
{
    float alpha = atlasTex.Sample(atlasSampler, input.uv).a;
    return float4(color.rgb, alpha);
}

