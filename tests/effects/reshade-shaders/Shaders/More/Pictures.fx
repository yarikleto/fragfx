#include "Own.fxh"
texture Here < source = "Colors.png"; > { Width = 4; Height = 4; };
texture Gone < source = "Gone.png"; > { Width = 4; Height = 4; };
sampler HereSampler { Texture = Here; MagFilter = POINT; MinFilter = POINT; };
sampler GoneSampler { Texture = Gone; };
float3 ShowHere(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return tex2D(HereSampler, at).rgb; }
float3 ShowGone(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return tex2D(GoneSampler, at).rgb; }
technique Picture { pass { VertexShader = Corners; PixelShader = ShowHere; } }
technique NoPicture { pass { VertexShader = Corners; PixelShader = ShowGone; } }
