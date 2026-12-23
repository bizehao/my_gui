// Kit 透镜，以物理像素计算距离；返回预乘颜色，表面可处于合成图集的任意位置。
Texture2D scene : register(t0);
SamplerState linearClamp : register(s0);
cbuffer Lens : register(b0)
{
    float2 extent, center;
    float2 origin, inverseSize;
    float2 pointer;
    float radius, dpi;
    float blur, bend, dispersion, light;
    float4 tint;
    float hover, press, fusion, count;
    float4 peers[4];  // 邻居中心（相对当前透镜）、半尺寸
    float4 corners;
    float margin, thumb, enabled, hasScene;
};

float4 VS(uint id : SV_VertexID) : SV_Position
{
    return float4(id == 1 ? 3 : -1, id == 2 ? -3 : 1, 0, 1);
}

float box(float2 p, float2 h, float r)
{
    float2 q = abs(p) - h + r;
    return length(max(0, q)) + min(max(q.x, q.y), 0) - r;
}

float shape(float2 p, out bool owner)
{
    float2 h = extent * .5;
    float d = box(p,h,radius);
    float self = d;
    owner = true;
    [loop] for (int i=0; i<count; ++i)
    {
        float2 delta = peers[i].xy;
        float other = box(p-delta, peers[i].zw, corners[i]);
        if (other < self || (other == self && (delta.x < 0 || (delta.x == 0 && delta.y < 0))))
            owner = false;
        float s = saturate(1 - abs(d-other) / max(fusion,.001));
        d = min(d,other) - .25 * fusion * s*s;
    }
    return d;
}

float4 sampleScene(float2 pos, float lod)
{
    float2 uv = (origin + pos) * inverseSize;
    float2 stepUV = inverseSize * max(0, exp2(lod)-1) * .44;
    float4 c = scene.SampleLevel(linearClamp,uv,lod) * .36;
    c += scene.SampleLevel(linearClamp,uv+stepUV,lod) * .16;
    c += scene.SampleLevel(linearClamp,uv-stepUV,lod) * .16;
    stepUV.x = -stepUV.x;
    c += scene.SampleLevel(linearClamp,uv+stepUV,lod) * .16;
    c += scene.SampleLevel(linearClamp,uv-stepUV,lod) * .16;
    return c;
}

float4 PS(float4 screen : SV_Position) : SV_Target
{
    float2 p = screen.xy - center;
    bool owner;
    float d = shape(p,owner);
    if (!owner) return 0;
    float coverage = saturate(.5-d);
    float shadow = .17 * exp(-max(0,d) / (3.4*dpi)) * smoothstep(-.8, .9, 2*p.y/extent.y);
    shadow *= saturate((margin-d)/dpi);
    if (coverage == 0) return float4(0,0,0,shadow);

    bool ignored;
    float2 ex = float2(.55,0);
    float2 gradient = float2(shape(p+ex,ignored)-shape(p-ex,ignored),
                             shape(p+ex.yx,ignored)-shape(p-ex.yx,ignored));
    float2 n = gradient / max(.0001,length(gradient));
    float depth = max(-d,0);
    float bevel = clamp(min(extent.x,extent.y) * .21, 2*dpi, 15*dpi);
    float slope = 1 - smoothstep(0,bevel,depth);
    float edge = exp(-depth/(1.45*dpi));
    float face = dot(n,float2(-.52,-.854));
    float glint = pow(abs(face),5);
    float rim = exp(-abs(depth-.75*dpi)/(.62*dpi));
    float caustic = exp(-abs(depth-.58*bevel)/(.23*bevel)) * saturate(-face);
    float spot = length(pointer-p) / (dpi * (64 + 36*press));
    float shine = light * (.16*edge + rim*(.20 + .61*glint) + slope*.13*saturate(face)
                + .19*caustic + hover*exp(-spot*spot)*( .10+.34*slope+.12*press ));
    float shade = (.11*slope + .08*edge) * saturate(-face) + .05*press;
    float4 base = 0;
    if (hasScene > 0)
    {
        // 折射在圆角法线方向最强，中心保留原图；边缘的采样半径更小。
        float2 offset = n * (bevel * 1.28 * bend * slope * (1+.28*press));
        float2 hit = p - offset;
        float lod = log2(1 + blur*(1-.83*slope));
        base = sampleScene(hit,lod);
        if (dispersion > 0 && slope > .001)
        {
            float2 spread = offset * dispersion * .32;
            base.r = sampleScene(hit+spread,lod).r;
            base.b = sampleScene(hit-spread,lod).b;
            base.rgb = min(base.rgb,base.a);
        }
        // 小透镜要透出其下方实时绘制的轨道。
        base *= lerp(1, .39, thumb);
    }
    base = lerp(base,float4(tint.rgb,1),tint.a);
    base = lerp(base,float4(1,1,1,1),.065+.06*(1-enabled));
    base = lerp(base,float4(.055,.078,.115,1),shade);
    base = lerp(base,float4(1,1,1,1),saturate(shine));
    return lerp(float4(0,0,0,shadow),base,coverage);
}
