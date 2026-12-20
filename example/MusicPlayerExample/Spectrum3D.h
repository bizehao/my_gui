#pragma once

namespace music
{
    // One program for all 3D views. Changing parameters.x never recompiles HLSL.
    inline constexpr char SpectrumShader[] = R"hlsl(
cbuffer Spectrum : register(b1)
{
    float4 history[24 * 16]; // 24 frames, 64 packed levels per frame
};

float band(int i, int age)
{
    return history[age * 16 + (i >> 2)][i & 3];
}

float3 palette(float t)
{
    float3 c = lerp(float3(.12,.87,1), float3(.54,.32,1), saturate(2*t));
    return lerp(c, float3(1,.32,.55), saturate(2*t-1));
}

float lineGlow(float distance, float width)
{
    return saturate(1.0 - abs(distance) / width);
}

// Orthographic projection of 8 x 8 columns. Each diagonal is a depth layer.
// At a given x only one column per layer can cover the pixel.
float3 crystals(float2 p, float aa, float3 c)
{
    const float dx = .115, dy = .045;
    float x = p.x / dx;
    p.y += .175;
    [loop] for (int k = 0; k < 15; ++k)
    {
        int col = int(floor((x + k) * .5 + .5));
        int row = k - col;
        if (min(col,row) < 0 || max(col,row) > 7) continue;
        float u = x - (col - row);
        float edge = (.88 - abs(u)) * dy;
        if (edge < 0) continue;
        float y = p.y + (k - 7) * dy;
        float v = band(8 * row + col, 0);
        float h = .018 + .43 * v;
        float d = min(y + edge, h + edge - y);
        float3 hue = palette(.5 + .056*(col-row) + .05*sin(time));
        float3 side = hue * (.18 + .62 * saturate((y + edge) / h));
        side *= u < 0 ? 1.0 : .61;
        side += .21 * hue * lineGlow(u * dx, aa * 1.5);
        float3 cap = lerp(hue, 1., .28 + .36*v);
        float3 face = lerp(side, cap, smoothstep(-aa,aa,y + edge - h));
        face += .25 * lineGlow(y + edge - h, aa);
        c = lerp(c, face, smoothstep(-aa,aa,d));
    }
    return c;
}

// A tilted circular array. Intersect each camera ray with the rear and front
// walls separately, and composite the near side last to resolve occlusion.
float3 arena(float2 p, float aa, float3 c)
{
    const float r = .77, tilt = .36;
    p.y += .19;
    float floorR = length(float2(p.x, p.y / tilt));
    float3 blue = float3(.17,.61,1);
    c += blue * (.16 * exp(-12 * abs(floorR-r))
        + .45 * lineGlow(floorR - .87, aa*3)
        + .18 * lineGlow(floorR - .93, aa*2)
        + .24 * lineGlow(floorR - .56, aa*2));
    if (abs(p.x) >= r) return c;
    float z = sqrt(r*r - p.x*p.x);
    [unroll] for (int i = 0; i < 2; ++i)
    {
        float depth = i == 0 ? -z : z;
        float angle = frac(atan2(p.x, depth) / 6.2831853 + .5 + .038*time);
        float slot = angle * 64;
        float v = band(min(63, int(slot)), 0);
        float h = .025 + v * .48;
        float y = p.y + tilt * depth;
        float3 hue = palette(.5 + .5 * sin(angle * 6.2831853));
        float lit = i == 0 ? .68 : 1;
        float side = abs(frac(slot) - .5);
        float bar = smoothstep(0., .09, .45-side);
        float mask = smoothstep(-aa,aa,min(y,h-y));
        float3 face = hue * (.25 + .73*saturate(y/h)) * (.72 + .28 * z/r);
        face += .4 * smoothstep(.34,.45,side) * hue;
        face = lerp(face, .56 + hue*.6, smoothstep(h-.018,h-.01,y));
        c += hue * .14 * exp(-abs(y-h)*25) * lit;
        c = lerp(c, face*lit, mask * bar);
        c += hue * lineGlow(y, aa*1.6) * lit;
        if (i == 1 && y < 0)
            c += bar * hue * .34 * exp(y*13) * saturate(h*4);
    }
    return c;
}

// Perspective projection of successive FFT slices, newest at the front.
float3 ridges(float2 p, float aa, float3 c)
{
    [loop] for (int age = 23; age >= 0; --age)
    {
        float t = age / 23.;
        float scale = 1. / (1. + .8 * t);
        float u = (p.x + .05 - .32*t) / (1.68*scale) + .5;
        if (u < 0 || u > 1) continue;
        float x = u * 63.;
        int i = min(62, int(x));
        float a = band(i, age), b = band(i+1, age);
        float v = lerp(a,b,x-i);
        float base = -.475 + 1.32*(1.-scale);
        float y = base + .51 * v * scale;
        float d = p.y - y;
        float3 tint = palette(.1 + .68*t + .2*u);
        float light = .55 + .45 * v;
        float3 slope = tint * (.06 + .34 * exp(min(0.,d)*36)) * light;
        float grid = lineGlow(frac(x*.25 + .5) - .5, aa*12/scale);
        slope += grid * tint * .12;
        float fill = smoothstep(-aa,aa,p.y-base) * (1.-smoothstep(-aa,aa,d));
        c = lerp(c, slope, fill);
        // Convert vertical distance to perpendicular distance, even at sharp peaks.
        float slopeY = (b-a) * (.51 * 63. / 1.68);
        float normalD = d * rsqrt(1. + slopeY*slopeY);
        c += tint * light * (.22 * exp(-abs(d)*90) + lineGlow(normalD,1.3*aa));
    }
    return c;
}

// Project a spiral of luminous tiles on the inside of a cylinder.
float3 tunnel(float2 p, float aa, float3 c)
{
    const float tau = 6.2831853;
    float r = length(p);
    if (r < .05) return c;
    float z = 1. / r;
    float angle = atan2(p.y,p.x) / tau + .045*z + .026*time;
    float slot = 64 * frac(angle);
    float row = 3.2*z + time*2.6;
    float age = clamp((z-1.)*3., 0., 23.);
    int i = min(int(slot),63);
    float v = lerp(band(i,int(age)), band(i,min(23,int(age)+1)), frac(age));
    float3 ink = lerp(float3(.025,.85,1), float3(1,.17,.55), .5+.5*cos(angle*tau*2.));
    float2 edge = .5 - abs(frac(float2(slot,row))-.5);
    float2 width = aa * float2(10.2*z + 2.88*z*z, 3.2*z*z);
    float2 tile = smoothstep(.065-width, .065+width, edge);
    float energy = .09 + 1.25*v*v;
    float3 light = ink * energy * (.3 + .7*frac(row)) * tile.x*tile.y;
    light += (.3 + ink) * energy * tile.x * lineGlow(edge.y-.14, .06+width.y);
    light += ink * (.08 + .26*v) * exp(-edge.x*8);
    return c + light * smoothstep(.07,.38,r) * (1.-smoothstep(.76,1.22,r));
}

// A rotating sphere sampled in spherical coordinates, with a tilted equatorial ring.
float3 globe(float2 p, float aa, float3 c)
{
    const float r = .435;
    float2 q = float2(.96*p.x + .28*p.y, -.28*p.x + .96*p.y);
    float d = length(q);
    float3 mint = float3(.19,1,.84);
    c += mint * .28 * exp(-abs(d-r)*20);
    if (d < r)
    {
        float3 n = float3(q, sqrt(r*r-d*d)) / r;
        float lon = frac(atan2(n.x,n.z)/6.2831853 + .026*time) * 64;
        float lat = acos(clamp(n.y,-1.,1.)) / 3.14159265 * 32;
        float v = band(min(int(lon),63), min(int(abs(lat-16)),23));
        float3 hue = lerp(float3(.18,.32,1), mint, saturate(.35 + .5*n.y + .42*v));
        float spot = length((frac(float2(lon,lat))-.5) * float2(max(.3,length(n.xz)),1));
        float pointSize = .07 + .33*v;
        float dotMask = 1.-smoothstep(pointSize-.045, pointSize+.045, spot);
        float rim = pow(1.-n.z, 2.);
        c = hue * (.055 + .12*n.z + .85*rim + (.28+v)*dotMask + v*.32*exp(-spot*5));
        c += .5 * pow(saturate(dot(n,normalize(float3(-.6,.6,1)))), 16.);
    }
    float2 orbit = float2(q.x,q.y/.235);
    float radial = length(orbit);
    if (radial > .55 && (q.y < 0 || d > r))
    {
        float slot = 64 * frac(atan2(orbit.y,orbit.x)/6.2831853 - time*.04);
        float v = band(min(63,int(slot)),0);
        float tip = .665 + .24*v;
        float bar = smoothstep(.61,.63,radial) * (1.-smoothstep(tip,tip+.013,radial));
        float3 hue = lerp(mint,float3(.84,.6,1),saturate(.5+q.x*.65));
        float mask = bar * smoothstep(0.,.11,.44-abs(frac(slot)-.5));
        c = lerp(c, hue * (.39+v), mask);
        c += hue * (.6*lineGlow(radial-.59,aa*6) + .36*lineGlow(radial-.94,aa*5));
    }
    return c;
}

// Two strands move around the x axis. Draw the near strand over the connecting rungs.
float3 helix(float2 p, float aa, float3 c)
{
    float x = (.5 + p.x / 1.84) * 63.;
    if (x < -.5 || x > 63.5) return c;
    int i = clamp(int(floor(x+.5)),0,63);
    float v = band(i,0);
    float3 bg = c;
    float phase = time*1.35 + .62;
    float a = x*.205 + phase;
    float y = .33*sin(a);
    float z = cos(a);
    float rung = .33*sin(i*.205 + phase);
    float3 ice = float3(.02,.78,1), gold = float3(1,.49,.11);
    float3 tint = lerp(ice,gold,saturate(.5-.5*p.y*rung/(rung*rung+.001)));
    float dx = abs(x-i) * (1.84/63.);
    float bar = 1.-smoothstep(abs(rung),abs(rung)+aa,abs(p.y));
    c += tint * bar * (.13 + .88*v) * lineGlow(dx, .003+.009*v+aa);
    float scale = rsqrt(1.+5.43*z*z);
    [unroll] for (int j=0; j<2; ++j)
    {
        float side = (j==0 ? -1. : 1.) * (z<0 ? -1. : 1.);
        float3 hue = side > 0 ? ice : gold;
        float depth = .68 + .32*z*side;
        float dist = abs(p.y-side*y)*scale;
        float node = length(float2(dx,p.y-side*rung));
        float radius = (.006+.008*v) * depth;
        c += hue * depth * (.5+v) * (.44*exp(-dist*36) + lineGlow(dist, .005+aa));
        c = lerp(c, (.55+hue)*depth, 1.-smoothstep(radius-aa,radius+aa,node));
        c += hue * depth * v * .48 * exp(-node*32);
    }
    return lerp(bg,c,smoothstep(-.5,3.,min(x,63.-x)));
}

// parameters.yzw carry fast attack / slow release envelopes for bass, mids and treble.
float impact()
{
    return max(parameters.y, .75*parameters.z);
}

// Perspective lanes. New slices arrive at the near edge, older slices recede.
float3 highway(float2 p, float aa, float3 c)
{
    float kick = impact();
    float3 cyan = float3(.04,.77,1);
    float3 pink = float3(1,.06,.42);
    float y = .095 - p.y;
    c += pink * (.28+.26*kick)*exp(-abs(y)*8.);
    if (y < 0.)
    {
        float2 sun = float2(p.x,p.y-.235);
        float d = length(sun)-(.18+.074*kick);
        c += pink * .32*exp(-abs(d)*10.);
        float slice = smoothstep(.015,.09,frac(p.y*26.) - .28 + sun.y*2.);
        c = lerp(c, lerp(pink,float3(1,.8,.18),saturate(.45+2.3*sun.y)),
            (1.-smoothstep(-aa,aa,d))*slice);
        float bin = saturate(.5+p.x*.47)*63.99;
        float v = band(int(bin),0);
        float h = (.06+.28*v+.085*parameters.z)*smoothstep(.10,.58,abs(p.x));
        if (-y < h)
        {
            float edge = min(frac(bin),1.-frac(bin));
            c = float3(.055,.023,.14) + cyan * (.16+.7*v) *
                (lineGlow(h+y,aa*2.) + .3*lineGlow(edge,.14));
        }
        return c;
    }
    float z = 1./(.085+y);
    float lane = p.x*z*4. + 8.;
    float depth = z*2.9 + time*5.;
    float u = abs(frac(lane)-.5);
    float grid = lineGlow(.5-u,aa*6*z) + lineGlow(frac(depth+.5)-.5,aa*4*z*z);
    float3 hue = lerp(cyan,pink,saturate(.5+.5*p.x));
    c += hue * grid * .29;
    if (lane >= 0. && lane < 16.)
    {
        int age = clamp(int(z*2.9-3.),0,23);
        int i = int(lane)*4;
        float v = max(max(band(i,age),band(i+1,age)),max(band(i+2,age),band(i+3,age)));
        float bright = v*v*(.75+.64*kick);
        float tile = (1.-smoothstep(.34,.42,u)) * smoothstep(.36,.44,frac(depth));
        c += hue * bright * tile + (hue+.45)*bright * tile * lineGlow(frac(depth)-.9,.13);
    }
    float gate = y-.48+.22*kick;
    c += (cyan+.4)*kick*(lineGlow(gate,aa*4)+.42*exp(-abs(gate)*31));
    return c;
}

// Stereo pair with a moving diaphragm, bevelled surrounds and a spectrum around the rim.
float3 speakers(float2 p, float aa, float3 c)
{
    float kick = impact();
    float2 q = float2(abs(p.x)-.49,p.y);
    q.x *= 1.07;
    float r = length(q);
    float3 hue = lerp(float3(.03,.78,1),float3(1,.19,.055),smoothstep(-.05,.05,p.x));
    float angle = atan2(q.y,q.x+.00001);
    float slot = 32*frac(.5 + angle/6.2831853);
    float v = band(min(31,int(slot)) + (p.x < 0 ? 0 : 32),0);
    float light = .5+.5*sin(angle+.78);
    c += hue*(.19+.45*kick)*exp(-abs(r-.38)*16);
    if (r > .39)
    {
        float tip = .404+.082*v+.025*parameters.w;
        float strip = smoothstep(.04,.13,min(frac(slot),1.-frac(slot)));
        return c + hue * strip*(1.-smoothstep(tip-aa,tip+aa,r))*(.4+v);
    }
    float surround = .246+.055*kick;
    float cap = .092+.059*kick;
    float cone = saturate((r-cap)/(surround-cap));
    float metal = .075 + .35*pow(light,4.) + .11*pow(1.-light,3.);
    float3 face = metal * float3(.72,.79,1) * (.25+.75*cone);
    face += hue * (.15+.5*kick)*pow(1.-cone,4.);
    face += .045 * sin(r*600.);
    if (r < cap)
    {
        float3 n = float3(q,sqrt(max(0.,cap*cap-r*r)))/cap;
        float spec = pow(saturate(dot(n,normalize(float3(-.4,.56,1)))),10.);
        face = hue*(.16+.43*kick+.6*pow(1.-n.z,2.)) + .65*spec;
    }
    if (r > surround)
    {
        float t = saturate((r-surround)/(.37-surround));
        face = metal*(.12+.62*sin(t*3.14159)) + .025;
    }
    face += hue*(.45+.65*kick)*(lineGlow(r-.372,aa*3.)+lineGlow(r-cap,aa*2.));
    face += hue*exp(-abs(r-surround)*95.)*(.38+.55*kick);
    return face;
}

// A tilted vortex of comet sparks. Six elliptical orbits each carry a ring of
// sparks, and each orbit is squashed and turned differently, so the crossing
// rings read as depth. Sparks on the near half are larger and brighter.
float3 nebula(float2 p, float aa, float3 c)
{
    float kick = impact();
    float2 span = float2(resolution.x, resolution.y) * (aa*.5);
    float2 pn = p / (span*1.06);                       // -1..1 across the panel
    float an = aa / (span.x*1.06);                     // one pixel, in panel units
    float3 warm = float3(1.,.62,.30), mid = float3(.74,.32,1.), cool = float3(.14,.74,1.);
    float haze = length(pn*float2(.82,1.10));
    c += float3(.26,.17,.68) * (.11 + .15*kick) * exp(-haze*haze*2.2);
    [loop] for (int i = 0; i < 6; ++i)
    {
        float t = i / 5.;
        float R = .20 + .15*i;
        float squash = .34 + .05*i;
        float rot = .38*i + .10*time*(i & 1 ? 1. : -1.);
        float cs = cos(rot), sn = sin(rot);
        float2 e = float2(cs*pn.x + sn*pn.y, -sn*pn.x + cs*pn.y);
        e.y /= squash;
        float3 tint = lerp(warm, mid, saturate(t*1.8));
        tint = lerp(tint, cool, saturate(t*1.8 - 1.));
        float slot = band(min(63, int(frac(atan2(e.y,e.x)/6.2831853 + .5)*63.)), 0);
        c += tint * lineGlow(length(e) - R, an*1.7/squash) * (.04 + .18*slot);
        [loop] for (int j = 0; j < 14; ++j)
        {
            float q = j/14. + i*.137;
            float th = q*6.2831853 + time*(.60 - .06*i)*(i & 1 ? 1. : -1.)
                + .05*sin(time*1.3 + q*37.);
            float2 ct = float2(cos(th),sin(th));
            float near = sin(th);
            float2 d = e - ct * (R * (1. + .07*(frac(q*17.3) - .5)));
            float vb = band(min(63, int(frac(q*5.1 + i*.23)*63.)), 0);
            float size = max((.0045 + .0105*vb) * (1. + .55*near), an*1.1);
            float dn = dot(d, ct);
            float dt = dot(d, float2(-ct.y,ct.x));
            float tail = size*(4.6 + 3.8*frac(q*7.3));
            float shape = length(float2(dn/size, dt > 0. ? dt/size : dt/tail));
            float fade = dt > 0. ? 1. : pow(1. - saturate(-dt/tail), 1.2);
            float head = 1. - smoothstep(.75, 1.25, shape);
            float3 hue = lerp(tint, lerp(mid,cool,.5), .3*clamp(t*1.8 + .9*(frac(q*11.3)-.5),0.,1.));
            float tw = .74 + .26*sin(time*3.4 + q*40.);
            float bright = (.55 + 2.2*vb + .45*kick) * tw * (.55 + .45*saturate(near));
            c += hue * bright * fade * (head*.95 + .16*exp(-shape*2.4));
            c = lerp(c, hue*.50 + .45, (1. - smoothstep(.15,.85,shape))*fade*.62);
        }
    }
    float2 sc = pn*6.5;
    float2 cell = floor(sc);
    float2 f = frac(sc) - .5;
    float hs = frac(sin(dot(cell, float2(113.1,271.9)))*43758.5453);
    float2 so = (float2(frac(hs*53.1), frac(hs*97.7)) - .5)*.72;
    c += float3(.55,.62,1.) * exp(-dot(f - so, f - so)*1500.)
        * step(.55, hs) * (.08 + .22*hs) * (.65 + .35*sin(time*2. + hs*40.));
    float core = length(pn*float2(.85,1.2));
    c += float3(.62,.60,1.) * (.14 + .30*kick) * exp(-core*core*26.);
    c += float3(1.,.92,.78) * (.40 + .65*kick) * exp(-core*core*420.);
    return c;
}

// World to cube rotation, applied to both ray origin and direction.
float3 RotateToLocal(float3 v, float yaw, float pitch)
{
    float cy = cos(yaw), sy = sin(yaw);
    float cx = cos(pitch), sx = sin(pitch);
    v = float3(cy*v.x - sy*v.z, v.y, sy*v.x + cy*v.z);
    return float3(v.x, cx*v.y - sx*v.z, sx*v.y + cx*v.z);
}

// A rotating equalizer cube above a glowing stage. Rays are rotated into cube
// space so all six faces resolve with a single slab intersection.
float3 cube(float2 p, float aa, float3 c)
{
    float kick = impact();
    const float3 eye = float3(0., 0., 2.9);
    float3 rd = normalize(float3(p.x*.66, p.y*.66, -1.));
    if (rd.y < -.001)
    {
        float tp = -.86/rd.y;
        float3 hit = eye + rd*tp;
        float2 cell = abs(frac(hit.xz*1.3) - .5);
        float2 w = aa*1.2 + tp*float2(.010,.014);
        float fade = exp(-tp*.34);
        c += float3(.16,.30,.74)*(lineGlow(cell.x,w.x) + lineGlow(cell.y,w.y))*fade*(.30+.40*kick);
    }
    c += float3(.36,.34,.90)*exp(-dot(p,p)*1.35)*(.10+.16*kick);
    float3 half = float3(.90, .66, .78)*(1.+.05*kick);
    float yaw = .62 + .16*sin(time*.33);
    float pitch = -.55 - .06*sin(time*.27);
    float3 o = RotateToLocal(eye, yaw, pitch);
    float3 d = RotateToLocal(rd, yaw, pitch);
    float3 inv = 1./d;
    float3 t0 = (-half - o)*inv, t1 = (half - o)*inv;
    float3 tn = min(t0,t1), tf = max(t0,t1);
    float tNear = max(max(tn.x,tn.y),tn.z);
    float tFar = min(min(tf.x,tf.y),tf.z);
    if (tNear > tFar || tFar < 0.) return c;
    float3 q = o + d*max(tNear,0.);
    float3 an = abs(q)/half;
    int axis = 2;
    if (an.x >= an.y && an.x >= an.z) axis = 0;
    else if (an.y >= an.z) axis = 1;
    float sg = q[axis] >= 0. ? 1. : -1.;
    float3 n = float3(axis == 0 ? sg : 0., axis == 1 ? sg : 0., axis == 2 ? sg : 0.);
    float2 f = (axis == 0 ? float2(-q.z*sg, q.y)/half.zy
        : axis == 1 ? float2(q.x, -q.z*sg)/half.xz
        : float2(q.x*sg, q.y)/half.xy);
    float3 L = normalize(float3(-.45,.62,.65));
    float lit = .28 + .72*saturate(dot(n,L));
    float3 face = float3(.055,.065,.15)*lit
        + .35*pow(saturate(.5+.5*f.y),3.)*float3(.10,.12,.30)
        + .10*pow(saturate(dot(n,normalize(L + float3(0.,0.,1.)))),24.);
    float aw = aa*2.4;
    float2 grid = .5 - abs(frac(f*16.) - .5);
    face += float3(.20,.30,.72)*(lineGlow(grid.x,aw*4.) + lineGlow(grid.y,aw*4.))*.35;
    if (axis != 1)
    {
        int side = axis == 0 ? (sg > 0. ? 0 : 1) : (sg > 0. ? 2 : 3);
        float colF = (f.x*.5 + .5)*16.;
        int col = min(int(colF),15);
        float v = band(min(col*4 + side, 63), 0);
        float v2 = band(min(col*4 + side, 63), 3);
        float hgt = .05 + .82*pow(max(v,0.),1.1) + .05*v2;
        float v01 = f.y*.5 + .5;
        float barU = abs(frac(colF) - .5);
        float facing = smoothstep(.22, .38, -dot(n, d));
        float bar = (1.-smoothstep(.30-aw,.34+aw,barU)) * (1.-smoothstep(hgt-aw,hgt+aw,v01)) * facing;
        float3 hue = palette(.10 + .68*(colF*.0625) + .08*sin(time*.5 + side));
        float3 barColor = hue*(.30 + 1.05*v01/max(hgt,.02)) + .12*v2;
        barColor = lerp(barColor, float3(1.,.94,.86), .22*smoothstep(hgt-.02,hgt,v01));
        face = lerp(face, barColor, bar);
        face += facing*hue*(.26+.48*v)*(lineGlow(v01-hgt,aw*1.6) + .30*exp(-abs(v01-hgt)*40.));
        face += facing*float3(.22,.32,.75)*(.04+.10*v)*lineGlow(.5-barU,aw*2.5);
    }
    else
    {
        float r = length(f);
        float ang = atan2(f.y,f.x)/6.2831853 + .5;
        float v = band(min(int(frac(ang*16.)),15) + 32, 0);
        float rings = .5 + .5*sin(r*18. - time*2.4);
        face += float3(.08,.10,.24)*exp(-r*r*.9)*(.6+.6*kick);
        face += 1.7*palette(.35 + .5*frac(ang + time*.05))*rings*(.10+.45*v+.28*kick)*exp(-r*r*1.5);
        face += float3(.30,.52,1.)*lineGlow(r-(.28+.36*v+.06*kick), .018+.018*v)*(.65+1.2*v);
        face += float3(.45,.42,1.)*(.36+.70*v)*exp(-r*r*4.);
    }
    float edge = 1. - max(abs(f.x),abs(f.y));
    float3 edgeTint = palette(.68 + .30*sin(time*.4 + axis*.9));
    face += edgeTint*lineGlow(edge, aw*.55 + .002)*(.55+.35*kick);
    face += edgeTint*.08*pow(1. - saturate(-dot(n,d)),3.);
    return face;
}

float4 main(float2 uv : TEXCOORD0) : SV_Target
{
    float unit = min(resolution.x / 2.15, resolution.y / (parameters.x > 8.5 ? 1.84 : 1.26));
    float2 p = (uv - .5) * resolution / unit;
    p.y = -p.y;
    float aa = 1. / unit;
    float3 bg = float3(17,16,28) / 255.;
    float3 c = bg + float3(.09,.045,.19) * exp(-dot(p,p*float2(1.7,5.)));
    if (parameters.x < .5) c = crystals(p,aa,c);
    else if (parameters.x < 1.5) c = arena(p,aa,c);
    else if (parameters.x < 2.5) c = ridges(p,aa,c);
    else if (parameters.x < 3.5) c = tunnel(p,aa,c);
    else if (parameters.x < 4.5) c = globe(p,aa,c);
    else if (parameters.x < 5.5) c = helix(p,aa,c);
    else if (parameters.x < 6.5) c = highway(p,aa,c);
    else if (parameters.x < 7.5) c = speakers(p,aa,c);
    else if (parameters.x < 8.5) c = nebula(p,aa,c);
    else c = cube(p,aa,c);
    float2 fade = smoothstep(0., .06, min(uv, 1.-uv));
    return float4(lerp(bg,c,fade.x*fade.y),1);
}
)hlsl";
}
