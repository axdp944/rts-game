// Object-space coordinates keep the wear attached to each animated part.
float3 p = Position * .01;
float3 weights = abs(cross(ddx(p), ddy(p)));
weights = pow(weights / max(max(weights.x,weights.y), max(weights.z,.00000001)), 6);
weights /= max(dot(weights, 1), .001);
float3 wear = Texture2DSample(Wear,WearSampler,p.zy * float2(-1,1)).rgb * weights.x
            + Texture2DSample(Wear,WearSampler,p.xz * float2(1,-1)).rgb * weights.y
            + Texture2DSample(Wear,WearSampler,p.xy*.92).rgb * weights.z;
float metalPaint = smoothstep(.12,.38,Tint.r);
float rubber = smoothstep(.85,.92,Finish) * (1-metalPaint);
float low = saturate((1.49-p.z)/.63) * smoothstep(.60,.85,p.z);
float fender = exp(-7*abs(length(float2(min(abs(p.x-1.47),abs(p.x+1.58)),p.z-.506))-.59));
float weather = saturate(.15 + .53*low + .30*fender + .28*(1-weights.z));
float shade = 1 + (wear.r-.52)*(.30 + .85*weather);
float drip = smoothstep(.39,.75,wear.g) * (.04 + .23*low + .12*fender);
float3 color = Tint * shade * (1-drip);
color = lerp(color, float3(.18,.139,.089), metalPaint*saturate(low*.29+fender*.19)*wear.g);
color = lerp(color, float3(.089,.081,.061), wear.b*metalPaint*(.13+.70*weather));
color = lerp(color, float3(.13,.123,.106), rubber*(wear.r*.34+wear.b*.27));

// Subdued motor-pool stencils. Sample gradients before clipping to each patch.
float sx = sign(p.y);
float2 door = float2((p.x-.13)*sx/.92+.5, (1.213-p.z)/.11+.5);
float2 rear = float2((p.x+1.77)*sx/.69+.5, (1.556-p.z)/.057+.5);
float2 wing = float2((p.x-1.78)*sx/.34+.5, (1.229-p.z)/.034+.5);
float mask = 0;
if(abs(p.y)>.95 && weights.y>.6) {
    if(all(door>=0) && all(door<=1))
        mask += Texture2DSample(Marks,MarksSampler,float2(door.x,door.y*.25)).r;
    if(all(rear>=0) && all(rear<=1))
        mask += Texture2DSample(Marks,MarksSampler,float2(rear.x,.25+rear.y*.25)).r;
    if(all(wing>=0) && all(wing<=1))
        mask += Texture2DSample(Marks,MarksSampler,float2(wing.x,.75+wing.y*.25)).r;
}
color=lerp(color,float3(.083,.079,.062),saturate(mask)*(.73-.34*wear.b));
if(rubber>.5 && p.y>.16 && p.z>0) {
    float a=atan2(p.x,p.z);
    float2 tyre=float2(.5-a/2.3,(.391-length(p.xz))/.042+.5);
    if(all(tyre>=0) && all(tyre<=1))
        color += .028*Texture2DSample(Marks,MarksSampler,float2(tyre.x,.5+tyre.y*.25)).r;
}
return float4(color, saturate(Finish + (wear.r-.5)*.21 + wear.b*.08));
