#pragma once
texture ColorTexture : COLOR;
texture DepthTexture : DEPTH;
sampler Color { Texture = ColorTexture; MagFilter = POINT; MinFilter = POINT; };
sampler Depth { Texture = DepthTexture; MagFilter = POINT; MinFilter = POINT; };
void Corners(in uint id : SV_VertexID, out float4 position : SV_Position, out float2 at : TEXCOORD) {
    at = float2(id == 2 ? 2.0 : 0.0, id == 1 ? 2.0 : 0.0);
    position = float4(at * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}
