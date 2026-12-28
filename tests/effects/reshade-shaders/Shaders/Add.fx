#include "Own.fxh"
#ifndef STEP
#define STEP 0.0
#endif
uniform float Amount < ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; ui_step = 0.01; ui_label = "How much"; ui_tooltip = "Adds light"; > = 0.2;
uniform float3 Shade < ui_type = "color"; > = float3(1.0, 1.0, 1.0);
uniform int Mode < ui_type = "combo"; ui_items = "Add\0Take away\0"; > = 0;
uniform bool Swap = false;
uniform float Secret < hidden = true; > = 0.5;
float3 AddLight(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target {
    float3 color = tex2D(Color, at).rgb;
    if (Swap) color = color.bgr;
    return color + (Mode == 0 ? 1.0 : -1.0) * (Amount + STEP).xxx * Shade;
}
float3 Halve(float4 position : SV_Position, float2 at : TEXCOORD) : SV_Target { return tex2D(Color, at).rgb * 0.5; }
technique Add < ui_label = "Add light"; > { pass { VertexShader = Corners; PixelShader = AddLight; } }
technique Half { pass { VertexShader = Corners; PixelShader = Halve; } }
