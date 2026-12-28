#include "Own.fxh"
float3 Wrong(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target {
    return unknownThing;
}
technique Broken { pass { VertexShader = Corners; PixelShader = Wrong; } }
