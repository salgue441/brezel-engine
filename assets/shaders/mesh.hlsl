// Lit mesh with one directional light. Temporary: a real renderer will get its data from descriptors, not push
// constants. The light direction is pre-rotated into object space on the CPU, which is valid while the model
// transform is a rotation plus translation (no scale).
struct Push {
    float4x4 mvp;
    float4 color;
    float4 light_object; // xyz: direction towards the light, in object space
};
[[vk::push_constant]] Push push;

struct VSIn {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
};

struct VSOut {
    float4 position : SV_Position;
    float3 normal : NORMAL;
};

VSOut vs_main(VSIn input) {
    VSOut output;
    output.position = mul(push.mvp, float4(input.position, 1.0));
    output.normal = input.normal;
    return output;
}

float4 ps_main(VSOut input) : SV_Target {
    const float ambient = 0.18;
    const float diffuse = saturate(dot(normalize(input.normal), normalize(push.light_object.xyz)));
    return float4(push.color.rgb * (ambient + (1.0 - ambient) * diffuse), 1.0);
}
