
struct VSIn {
    float2 pos   : POSITION;
    float4 color : COLOR;
};
struct PSIn {
    float4 pos   : SV_POSITION;
    float4 color : COLOR;
};
PSIn VSMain(VSIn input) {
    PSIn o;
    o.pos = float4(input.pos, 0.0f, 1.0f);
    o.color = input.color;
    return o;
}
float4 PSMain(PSIn input) : SV_TARGET {
    return input.color;
}
