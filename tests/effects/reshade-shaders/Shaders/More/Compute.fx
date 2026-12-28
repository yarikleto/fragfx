#include "Own.fxh"
texture Counted { Width = 8; Height = 8; Format = R32F; };
storage CountedStorage { Texture = Counted; };
void Count(uint3 id : SV_DispatchThreadID) { tex2Dstore(CountedStorage, id.xy, 1.0); }
float3 Same(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return tex2D(Color, at).rgb; }
technique Counts { pass { ComputeShader = Count<8, 8>; DispatchSizeX = 1; DispatchSizeY = 1; } }
technique Plain { pass { VertexShader = Corners; PixelShader = Same; } }
