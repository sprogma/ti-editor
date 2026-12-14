cbuffer UBO : register(b0, space1)
{
    float4x4 mvp;
};

struct VSInput
{
    float2 pos : TEXCOORD0;
    float2 uv  : TEXCOORD1;
};

struct VSOutput
{
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
};

VSOutput main(VSInput input)
{
    VSOutput output;
    output.pos = mul(mvp, float4(input.pos, 0.0f, 1.0f));
    output.uv = input.uv;
    return output;
}

