#pragma once
namespace lume::platform::windows::dock_genie {
inline constexpr char Shader[] = R"(
cbuffer Scene : register(b0) {
    float4 windowRect, iconRect;
    float2 canvasSize;
    float progress, edge;
    float zoom, effect;
};
struct Vertex { float4 pos : SV_POSITION; float2 uv : TEXCOORD; float light : TEXCOORD1; };
float ease(float t) { t=saturate(t); return t*t*(3-2*t); }
Vertex vs(uint id : SV_VertexID) {
    float row=(id/2)/96.0;
    float column=id%2;
    bool side=edge>=2;
    float2 uv=side ? float2(row,column) : float2(column,row);
    float2 source=windowRect.xy+uv*windowRect.zw;
    float2 target=iconRect.xy+uv*iconRect.zw;
    float2 xy=lerp(source,target,ease(progress));
    float light=1;
    if (effect>.5 && zoom<.5) {
        float t=saturate(progress), e=ease(t);
        float2 size=lerp(windowRect.zw,iconRect.zw,e);
        float2 from=windowRect.xy+windowRect.zw*.5, to=iconRect.xy+iconRect.zw*.5;
        float2 center=lerp(from,to,e), local=(uv-.5)*size;
        if(effect<1.5) {
            // Ease-out back: small arrival overshoot, reversed on restore.
            float u=t-1, spring=1+2.1*u*u*u+1.1*u*u;
            center=lerp(from,to,spring);
            local=(uv-.5)*lerp(windowRect.zw,iconRect.zw,saturate(spring));
            local*=1+.055*sin(3.14159265*t)*sin(3*3.14159265*t);
        } else if(effect<2.5) {
            // Rotate the textured card around its Dock-facing hinge axis.
            float angle=3.14159265*e, depth;
            if(side){depth=local.x*sin(angle);local.x*=cos(angle);}
            else{depth=local.y*sin(angle);local.y*=cos(angle);}
            local/=max(.72,1+depth/(max(size.x,size.y)*2.6));
            light=.65+.35*abs(cos(angle));
        } else if(effect<3.5) {
            // Four hinged panels; each strip keeps the original texture UV.
            float bend=sin(3.14159265*t), depth=side?uv.x:uv.y;
            float panel=min(floor(depth*4),3), within=depth*4-panel;
            float hinge=(fmod(panel,2)<1?within:1-within);
            float perspective=1+.26*bend*hinge;
            if(side){local.x*=1-.72*bend;local.y/=perspective;}
            else{local.y*=1-.72*bend;local.x/=perspective;}
            light=1-.30*bend*(fmod(panel,2)<1?1: .35);
        }
        xy=center+local;
    } else if (zoom<.5) {
        // Measure depth from the far edge of the window toward the icon.
        // Each border follows a smooth shoulder, a bend, and a narrow neck.
        bool reverse=edge==1 || edge==2;
        float depth=reverse ? 1-row : row;
        float gather=ease(progress/.52);
        float feed=ease((progress-.20)/.80);
        float along=lerp(depth,1,feed);
        float neck=smoothstep(.13,.93,along);
        neck=neck*neck*(3-2*neck);
        float crossMix=gather*neck;
        if (side) xy.y=lerp(source.y,target.y,crossMix);
        else xy.x=lerp(source.x,target.x,crossMix);

        float start=side ? windowRect.x : windowRect.y;
        float finish=side ? iconRect.x : iconRect.y;
        float extent=side ? windowRect.z : windowRect.w;
        float iconExtent=side ? iconRect.z : iconRect.w;
        float farEdge=reverse ? start+extent : start;
        float lip=reverse ? start : start+extent;
        float targetFar=reverse ? finish+iconExtent : finish;
        float targetLip=reverse ? finish : finish+iconExtent;
        // A deeply overlapping window can extend beyond the icon. Keep its
        // sections in order even when the mouth travels back into the window.
        float travel=(targetLip-lip)*(reverse ? -1 : 1);
        float reach=lerp(feed,ease(progress/.64),saturate(1+travel/max(extent,1)));
        float axial=lerp(lerp(farEdge,targetFar,feed),lerp(lip,targetLip,reach),depth);
        if (side) xy.x=axial; else xy.y=axial;
    }
    Vertex v;
    v.pos=float4(xy/canvasSize*float2(2,-2)+float2(-1,1),0,1);
    v.uv=uv; v.light=light;
    return v;
}
Texture2D picture : register(t0);
SamplerState linearClamp : register(s0);
float4 ps(Vertex v) : SV_TARGET {
    float2 size=lerp(windowRect.zw,iconRect.zw,ease(progress));
    float radius=min(8.0,min(size.x,size.y)*.15);
    float2 q=abs((v.uv-.5)*size)-size*.5+radius;
    float mask=saturate(.5-(length(max(q,0))+min(max(q.x,q.y),0)-radius));
    if (zoom<.5) {
        if(effect>3.5) mask*=1-ease(progress);
        else mask*=1-ease((progress-.86)/.14);
    }
    return float4(picture.Sample(linearClamp,v.uv).rgb*(mask*v.light),mask);
}
)";
}
