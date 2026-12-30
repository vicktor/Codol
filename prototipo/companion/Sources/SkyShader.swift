// Runtime compilation keeps the same renderer in the signed Mac build,
// Xcode and the phone without downloading a separate Metal toolchain.
enum SkyShader {
    static let source = #"""
    #include <metal_stdlib>
    using namespace metal;
    struct SkyFragment { float4 position [[position]]; float2 uv; };
    vertex SkyFragment skyVertex(uint id [[vertex_id]]) {
        float2 p = float2((id << 1) & 2, id & 2);
        return {float4(p.x*2.f-1.f,1.f-2.f*p.y,0.f,1.f),p};
    }
    inline float speck(float2 p) {
        float3 n = fract(float3(p.x,p.y,p.x) * float3(.1031,.103,.0973));
        n += dot(n,n.yzx + 33.33);
        return fract((n.x+n.y)*n.z);
    }
    inline float noise3(texture3d<float> volume, float3 p) {
        constexpr sampler linearRepeat(coord::normalized, address::repeat, filter::linear);
        return volume.sample(linearRepeat,p/64.f,level(0.f)).r;
    }
    inline float detail(texture3d<float> volume, float3 p) {
        // Tilt consecutive octaves to break up horizontal grid lines.
        float n = .54*noise3(volume,p);
        p = p.yzx*2.08 + 14.19;
        n += .26*noise3(volume,p);
        p = p.zxy*2.13 - 9.23;
        n += .13*noise3(volume,p);
        return n + .07*noise3(volume,p.zxy*2.17);
    }
    inline float starsAt(float2 uv,float t,float count) {
        float2 p = uv*count, cell = floor(p);
        float a = speck(cell);
        float2 d = fract(p)-.18-.64*float2(speck(cell+17.),speck(cell-9.));
        float r = length(d);
        return step(.77,a)*(.40+.23*sin(a*815.+t*1.6))*
            (exp(-r*r*410.) + .24*exp(-r*r*48.));
    }
    inline float flakes(float2 uv,float t,float scale,float wind) {
        float2 p = uv*scale;
        float seed = speck(floor(p.xx)+.23);
        p.y -= t*(1.+seed)*2.1;
        float2 cell = floor(p);
        float r = speck(cell+21.4);
        float2 q = fract(p)-.5;
        q.x += .20*sin(t*1.65+r*66.) + .17*(seed-.5);
        q.y += .28*(r-.5);
        float rad = (.018+.053*r);
        return step(.47,r)*(1.-smoothstep(rad*.25,rad+.032,length(q)));
    }
    // March through a layer of water vapour toward the horizon. Each
    // sample attenuates the view and casts a short shadow away from the sun.
    inline float4 bank(texture3d<float> volume,float2 uv,float t,float cover,float storm,float daylight,float breeze) {
        float3 dir = normalize(float3((uv.x-.5)*1.6,1.04-uv.y,1.0));
        float3 motion = float3(-t*breeze, .018*t, .034*t);
        float scatter = .0;
        float trans = 1.;
        float3 color = 0.;
        float jitter = .30+speck(floor(uv*466.))*.23;
        float3 towardLight = normalize(float3(.45-uv.x,.7,-.38));
        float stepSize = 1./20.;
        for(int i=0;i<20;i++) {
            float h = (float(i)+jitter)*stepSize;
            float3 p = dir*((1.06+h*1.20)/max(dir.y,.18));
            p *= float3(1.69,2.1,1.69);
            p += float3(21.33,15.92,44.82)+motion;
            float edge = 1.0 - 4.0*h*(1.-h);
            float threshold = .70 - cover*.43 + edge*.25;
            float d = detail(volume,p)-threshold;
            if(d > 0.) {
                float shade = max(0.,detail(volume,p+towardLight*.27)-threshold);
                float light = exp(-shade*7.7) * (.58+.42*h);
                float alpha = 1.-exp(-d*2.15/dir.y);
                float3 base = mix(float3(.37,.49,.69),float3(.12,.21,.33),storm);
                float3 top = mix(float3(1.02,1.01,1.0),float3(.79,.88,.95),storm);
                float3 cloud = mix(base,top,saturate(light+.21*h));
                cloud *= mix(float3(.29,.36,.53),float3(1.),daylight);
                color += cloud*alpha*trans;
                scatter += light*trans*alpha;
                trans *= 1.-alpha;
                if(trans < .015) break;
            }
        }
        color += float3(.8,.71,.47)*scatter*.06*daylight;
        return float4(color,trans);
    }
    fragment float4 skyPass(SkyFragment in [[stage_in]],constant float4 *arg [[buffer(0)]],
                            texture3d<float> volume [[texture(0)]]) {
        float2 uv = in.uv;
        float t = arg[0].x, daylight = arg[0].y, cover = arg[0].z, storm = arg[0].w;
        float wind = arg[1].x, rain = arg[1].y, fog = arg[1].z, snow = arg[1].w;
        float breeze = .024+wind*.118;
        float2 sun = float2(.435+.03*sin(.08*t),.236+.013*cos(t*.13));
        float2 s = uv - sun;
        float r = length(s);
        float horizon = smoothstep(-.08,.94,uv.y);
        float3 sky = mix(float3(.045,.31,.72),float3(.62,.85,.98),sqrt(horizon));
        sky = mix(sky, float3(.99,.74,.46), smoothstep(.60,.99,uv.y)*.8);
        float3 night = mix(float3(.018,.04,.16),float3(.23,.36,.60),horizon);
        float3 color = mix(night,sky,daylight);
        float halo = exp(-r*7.25);
        float disk = 1.-smoothstep(.067,.070,r);
        if(daylight>.5) {
            float angle = atan2(s.y,s.x);
            float flare = pow(saturate(.5+.5*cos(angle*12.+.15*t + .4*sin(angle*5.))),16.);
            flare += .36*pow(saturate(.5+.5*cos(angle*24.-.18*t)),10.);
            color += float3(1.,.72,.24)*(halo*.84 + .50*flare*exp(-r*8.6));
            color += float3(1.,.83,.48)*exp(-abs(r-.066)*55.)*.38;
            color = mix(color,float3(1.,1.,.955),disk);
        } else {
            color += float3(.70,.82,1.)*(starsAt(uv,t,24.)+.70*starsAt(uv+.22,t*.75,43.));
            color += float3(.43,.58,.84)*halo*.60;
            float3 normal = float3(s/.069,sqrt(saturate(1.-dot(s,s)/(.069*.069))));
            float light = smoothstep(-.055,.16,dot(normal,normalize(float3(-.84,-.36,.52))));
            float crater = detail(volume,float3(s*80.,3.));
            color = mix(color,float3(.84,.9,1.)*(.72+.41*crater)*(.21+.79*light),disk);
        }
        color = mix(color, float3(.33,.46,.59)*(.53+.47*daylight),storm*.8);
        if(cover>.001) {
            float4 clouds = bank(volume,uv,t,cover,storm,daylight,breeze);
            color = color*clouds.a+clouds.rgb;
            color += halo*float3(.98,.85,.67)*(.18-.09*daylight)*(1.-storm);
        } else {
            // Wisps of high cirrus in an otherwise clear sky.
            float cirrus = detail(volume,float3(uv.x*2.6-t*breeze,uv.y*13.+uv.x*4.,1.+.04*t));
            color += smoothstep(.56,.84,cirrus)*float3(.2,.21,.24)*(.25+.75*daylight);
        }
        if(fog>.01) {
            float mist = detail(volume,float3(uv.x*2.4-.075*t,uv.y*8.,.10*t));
            mist += .58*detail(volume,float3(uv.x*3.4+.091*t,uv.y*16.+.4*sin(uv.x*5.),7.+.06*t));
            float3 vapor = mix(float3(.37,.47,.59),float3(.86,.91,.92),daylight);
            color = mix(color,vapor,saturate((.27+.54*mist+.24*uv.y)*fog));
            color += (.5-mist)*.23+halo*.12;
            // Distant ridges give the moving fog banks a depth reference.
            for(int ridge=0;ridge<3;ridge++) {
                float j = float(ridge);
                float y = .37 + .124*j + .07*sin(5.1*uv.x+j*3.4)
                        + .095*detail(volume,float3(uv.x*9.,j*5.,9.))
                        + .022*noise3(volume,float3(uv.x*117.,j*8.,2.));
                float line = smoothstep(y-.006,y+.009,uv.y);
                float haze = detail(volume,float3(uv.x*2.9-t*(.08+j*.05),uv.y*15.,j*12.+.08*t));
                float clear = saturate(1.14-1.11*haze-2.95*(uv.y-y));
                color = mix(color,float3(.10,.19,.28)*(.32+.68*daylight),line*clear*(.28+.17*j));
            }
        }
        if(arg[2].x>.5) {
            // A soft pulse of light from behind the cloud deck, no strobing.
            float pulse = exp(-pow(abs(fmod(t,9.3)-3.5)*2.8,2.));
            float trunk = .58-.33*uv.y+.21*(noise3(volume,float3(uv.y*11.,1.,3.))-.5)
                          + .048*(noise3(volume,float3(uv.y*54.,1.,5.))-.5);
            float path = abs(uv.x-trunk);
            float flash = (exp(-path*380.)+.31*exp(-path*36.)) * (1.-smoothstep(.25,.57,uv.y));
            color += pulse*float3(.72,.76,1.)*(flash+.26*exp(-length(uv-float2(.62,.27))*2.));
        }
        if(snow>.0) {
            float2 p = uv - float2(t*.03*wind,0.);
            float flake = .33*flakes(p,t,16.,wind)+.58*flakes(p+.3,t,10.,wind)+.86*flakes(p-.15,t,6.,wind);
            color = mix(color,float3(.98,.99,1.),saturate(flake*snow));
        }
        return float4(saturate(color),1.);
    }
    """# + "\n" + GlassShader.source + "\n" + #"""
    fragment float4 glassPass(SkyFragment in [[stage_in]],constant float4 *arg [[buffer(0)]],
                              texture2d<float> sky [[texture(0)]]) {
        constexpr sampler readSky(coord::normalized, address::clamp_to_edge, filter::linear);
        float2 uv = in.uv, q = uv-.5;
        float r = length(q);
        if(r>.504) return float4(0.,0.,0.,1.);
        float t=arg[0].x, wind=arg[1].x, rain=arg[1].y;
        float4 drop = float4(0.);
        if(rain>.001) drop = wetGlass(uv,t,rain,wind);
        float2 p = uv+drop.xy;
        float3 color = sky.sample(readSky,p,level(0.f)).rgb;
        if(rain>.001) {
            color += rainStreaks(p,t,rain,wind)*float3(1.32,1.48,1.70);
            color = color*(1.-saturate(drop.w)) + float3(.85,.96,1.)*drop.z;
        }
        color *= 1.-.28*smoothstep(.35,.52,r);
        return float4(saturate(color),1.);
    }
    """#
}
