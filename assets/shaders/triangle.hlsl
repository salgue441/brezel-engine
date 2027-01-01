// Coloured triangle generated from the vertex index; no vertex buffer needed.
struct VSOut {
    float4 position : SV_Position;
    float3 color : COLOR0;
};

VSOut vs_main(uint id : SV_VertexID) {
    static const float2 positions[3] = {float2(0.0, -0.6), float2(0.6, 0.6), float2(-0.6, 0.6)};
    static const float3 colors[3] = {float3(1.0, 0.35, 0.2), float3(0.2, 0.8, 0.4), float3(0.25, 0.45, 1.0)};

    VSOut output;
    output.position = float4(positions[id], 0.0, 1.0);
    output.color = colors[id];
    return output;
}

float4 ps_main(VSOut input) : SV_Target {
    return float4(input.color, 1.0);
}
