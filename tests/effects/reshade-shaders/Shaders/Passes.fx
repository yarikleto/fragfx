#include "Own.fxh"
uniform float Time < source = "timer"; >;
uniform int Count < source = "framecount"; >;
uniform float Swing < source = "pingpong"; min = 0.0; max = 1.0; step = 1.0; >;
uniform int Luck < source = "random"; min = 0; max = 200; >;
uniform float2 Sums[2] = { float2(0.1, 0.2), float2(0.3, 0.4) };
texture Small { Width = BUFFER_WIDTH / 2; Height = BUFFER_HEIGHT / 2; Format = RGBA16F; MipLevels = 5; };
texture Before { Width = 1; Height = 1; Format = R32F; };
texture Now { Width = 1; Height = 1; Format = R32F; };
sampler SmallSampler { Texture = Small; };
sampler BeforeSampler { Texture = Before; };
sampler NowSampler { Texture = Now; };
float4 Shrink(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return tex2D(Color, at); }
float3 Average(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return tex2Dlod(SmallSampler, float4(0.5, 0.5, 0, 4)).rgb; }
float Grow(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return tex2D(BeforeSampler, 0.5).x + 1.0; }
float Keep(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return tex2D(NowSampler, 0.5).x; }
float3 ShowRuns(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return float3(tex2D(NowSampler, 0.5).x / 255.0, Count / 255.0, Time / 25500.0); }
float3 ShowChance(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return float3(Luck / 255.0, Swing, 0.0); }
float3 ShowDepth(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return tex2D(Depth, at).xxx; }
float3 ShowPlace(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return float3(at, 0.0); }
float3 ShowSums(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return float3(Sums[0].y, Sums[1].x, Sums[1].y); }
float4 Red(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return float4(1.0, 0.0, 0.0, 0.5); }
void LeftHalf(float4 position : SV_Position, float2 at : TEXCOORD) { if (at.x > 0.5) discard; }
technique Blurred { pass { VertexShader = Corners; PixelShader = Shrink; RenderTarget = Small; } pass { VertexShader = Corners; PixelShader = Average; } }
technique Runs { pass { VertexShader = Corners; PixelShader = Grow; RenderTarget = Now; } pass { VertexShader = Corners; PixelShader = Keep; RenderTarget = Before; } pass { VertexShader = Corners; PixelShader = ShowRuns; } }
technique Chances { pass { VertexShader = Corners; PixelShader = ShowChance; } }
technique Far { pass { VertexShader = Corners; PixelShader = ShowDepth; } }
technique Place { pass { VertexShader = Corners; PixelShader = ShowPlace; } }
technique Sum { pass { VertexShader = Corners; PixelShader = ShowSums; } }
technique Mixed { pass { VertexShader = Corners; PixelShader = Red; BlendEnable = true; SrcBlend = SRCALPHA; DestBlend = INVSRCALPHA; } }
technique Cut {
    pass { VertexShader = Corners; PixelShader = LeftHalf; RenderTargetWriteMask = 0; StencilEnable = true; StencilPass = REPLACE; StencilRef = 1; }
    pass { VertexShader = Corners; PixelShader = Red; StencilEnable = true; StencilFunc = EQUAL; StencilRef = 1; }
}
technique Linear { pass { VertexShader = Corners; PixelShader = Red; SRGBWriteEnable = true; BlendEnable = true; SrcBlend = SRCALPHA; DestBlend = INVSRCALPHA; } }
