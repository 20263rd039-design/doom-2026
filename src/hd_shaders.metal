#include <metal_stdlib>
using namespace metal;
// hd_types.h is placed before this text.

struct Vert { packed_float3 pos; packed_float2 uv; packed_float3 n, t; float light, glow, alpha; };
struct PVert { packed_float3 pos; packed_float4 color; packed_float2 uv; float seed; };

constexpr sampler rep (filter::linear, mip_filter::linear, address::repeat, max_anisotropy(4));
constexpr sampler hgt (filter::linear, mip_filter::nearest, address::repeat);
constexpr sampler cla (filter::linear, mip_filter::linear, address::clamp_to_edge);
constexpr sampler pnt (filter::nearest, address::clamp_to_edge);
constexpr sampler cmp (filter::linear, compare_func::less, address::clamp_to_edge);

static float hash (float2 p)
{
    float3 q = fract (float3 (p.xyx)*0.1031);
    q += dot (q, q.yzx+33.33);
    return fract ((q.x+q.y)*q.z);
}
static float noise (float2 p)
{
    float2 i = floor (p), f = fract (p);
    f = f*f*(3-2*f);
    return mix (mix (hash (i), hash (i+float2 (1,0)), f.x),
		mix (hash (i+float2 (0,1)), hash (i+1), f.x), f.y);
}
static float fbm (float2 p, int n)
{
    float s = 0, a = 0.5;
    for (int i=0 ; i<n ; i++) { s += a*noise (p); p = p*2.03+17.1; a *= 0.5; }
    return s;
}
static float ign (float2 p, float frame)
{
    p += 5.588238*fmod (frame, 64.0);
    return fract (52.9829189*fract (dot (p, float2 (0.06711056, 0.00583715))));
}

// ------------------------------------------------------------------- g-buffer

struct GV
{
    float4 pos [[position]];
    float3 wpos, n, t;
    float2 uv;
    float light, glow, alpha;
};
struct GOut
{
    float4 albedo [[color(0)]];		// rgb, emissive/8
    float4 normal [[color(1)]];		// xyz, roughness
    float4 mat [[color(2)]];		// metal, sector light, kind/8, cavity
};

vertex GV gvert (uint i [[vertex_id]], constant Vert* v [[buffer(0)]], constant hdframe_t& f [[buffer(1)]])
{
    GV o;
    o.wpos = v[i].pos;
    o.pos = f.viewproj*float4 (o.wpos, 1);
    o.n = v[i].n; o.t = v[i].t; o.uv = v[i].uv;
    o.light = v[i].light; o.glow = v[i].glow; o.alpha = v[i].alpha;
    return o;
}

template<bool holes>
static GOut surface (GV in, constant hdframe_t& f, constant hdmaterial_t& m,
	texture2d<float> alb, texture2d<float> nrm, texture2d_array<float> det,
	texture2d_array<float> photo, texture2d_array<float> relief)
{
    GOut o;
    int kind = int (m.kind);
    float3 V = f.cam.xyz-in.wpos;
    float dist = length (V);
    V /= dist;
    float3 N = normalize (in.n), T = normalize (in.t);
    float2 uv = in.uv;

    if (kind == K_SKY)
    {
	o.albedo = 0; o.normal = float4 (0,0,1,1); o.mat = float4 (0, 0, K_SKY/8.0, 1);
	return o;
    }
    float3 B = cross (N, T);
    if (abs (N.z) > 0.5) B = float3 (0, -1, 0); else if (kind != K_SPRITE) B = float3 (0, 0, -1);
    float2 size = float2 (m.w, m.h);
    float2 dx = dfdx (uv), dy = dfdy (uv);

    if (kind == K_LIQUID)
    {
	float t = f.jitter.z;
	float2 p = in.wpos.xy;
	uv += 0.02*float2 (sin (t*0.8+p.y*0.05), cos (t*0.7+p.x*0.05));
	float2 w = det.sample (rep, p*0.0035+t*float2 (0.012,0.007), 3).xy*2-1;
	w += det.sample (rep, p*0.0062-t*float2 (0.010,0.016), 3).xy*2-1;
	w += 0.6*(det.sample (rep, p*0.0017+t*float2 (-0.005,0.006), 3).xy*2-1);
	N = normalize (float3 (w*0.35, N.z));
	float3 c = alb.sample (rep, uv).rgb;
	float e2 = nrm.sample (rep, uv).a;
	o.albedo = float4 (c*0.6, saturate ((e2*0.7+0.3)*m.emissive/8));
	o.normal = float4 (N, m.rough);
	o.mat = float4 (0, in.light, K_LIQUID/8.0, 1);
	return o;
    }

    // Relief: walk along the view ray through the height map.
    if (kind != K_SPRITE && dist < 500)
    {
	float3 vt = float3 (dot (V, T), dot (V, B), dot (V, N));
	float depth = 2.6*m.bump*(1-dist/500);
	float2 step = -vt.xy/max (vt.z, 0.3)*depth/size/12;
	float lod = max (log2 (max (length (dx*size), length (dy*size))*4), 0.0);
	bool real = m.photo > 0 && m.blend > 0.7;
	uint pl = uint (max (m.photo-1, 0.0));
	float2 ps = size/max (m.span, 1.0);
	float lod2 = lod+3-log2 (max (m.span, 1.0)/128*4)-1;
	#define HEIGHT(q) (1-(real ? relief.sample (hgt, (q)*ps, pl, level (max (lod2, 0.0))).a : nrm.sample (hgt, (q), level (lod)).b))
	float layer = 0, h = HEIGHT (uv);
	for (int i=0 ; i<12 && layer<h ; i++)
	{
	    uv += step;
	    layer += 1/12.0;
	    h = HEIGHT (uv);
	}
    }

    float4 c;
    float4 n;
    if (kind == K_SPRITE)
    {
	c = alb.sample (cla, uv);
	n = nrm.sample (cla, uv);
    }
    else
    {
	c = alb.sample (rep, uv, gradient2d (dx, dy));
	n = nrm.sample (rep, uv, gradient2d (dx, dy));
    }
    if (holes && c.a < 0.5)
	discard_fragment ();
    if (holes && in.alpha < 0.99 && ign (in.pos.xy, f.jitter.w) > in.alpha)
	discard_fragment ();

    float3 tn = float3 (n.xy*2-1, 0);
    float rough = m.rough, cavity = 1, metal = m.metal, real = 0;
    if (kind != K_SPRITE && m.photo > 0)
    {
	// The photograph gives the surface, the old picture its colors at
	// large and whatever glows, signs and machines included.
	uint pl = uint (m.photo-1);
	float2 q = uv*size/m.span, qx = dx*size/m.span, qy = dy*size/m.span;
	float3 ph = photo.sample (rep, q, pl, gradient2d (qx, qy)).rgb, mean = photo.sample (rep, q, pl, level (10)).rgb;
	float4 rl = relief.sample (rep, q, pl, gradient2d (qx, qy));
	float3 low = alb.sample (rep, uv, level (max (log2 (max (size.x, size.y))-0.5, 0.0))).rgb;
	const float3 Y = float3 (0.25, 0.65, 0.1);
	float ll = dot (low, Y), lm = max (dot (mean, Y), 0.01);
	low = mix (float3 (ll), low, 0.8);
	float3 own = low*ph/max (mean, 0.02), shot = ph*(ll/lm);
	float3 full = mix (own, shot, 0.45);
	real = m.blend*(1-smoothstep (0.15, 0.5, n.a*saturate (m.emissive)));
	float3 over = c.rgb*mix (float3 (1), clamp (ph/lm, 0.3, 1.8), 0.6);
	c.rgb = m.blend > 0.7 ? mix (c.rgb, full, real) : mix (c.rgb, over, saturate (real*2));
	c.rgb *= 1+1.0*real;		// photographs are darker than drawings
	float2 pn = rl.xy*2-1;
	tn.xy = m.blend > 0.7 ? mix (tn.xy, pn*1.1, real) : tn.xy+pn*real;
	rough = mix (rough, clamp (rl.z, 0.12, 1.0), real);
	metal = mix (metal, m.shine, real);
    }
    if (kind != K_SPRITE)
    {
	// Fine structure the old textures never had.
	float2 p = uv*size;
	float fade = saturate (1.3-dist/420);
	if (fade > 0)
	{
	    float4 d = det.sample (rep, p/64, uint (min (kind, 3)));
	    fade *= 1-real*0.9;
	    tn.xy += (d.xy*2-1)*(kind == K_METAL ? 0.16 : 0.7)*fade;
	    c.rgb *= mix (1.0, 0.72+0.56*d.z, fade);
	}
	// Large stains break up the tiling.
	float g = det.sample (rep, (in.wpos.xy+in.wpos.z*float2 (0.8,1.3))*0.0021, 0).z;
	c.rgb *= 0.68+0.66*g;
	rough = saturate (rough + (g-0.45)*mix (0.5, 0.25, real) + (0.5-n.b)*0.4*(1-real));
	cavity = mix (saturate (0.45+n.b*1.1), 1.0, real*0.8);
	tn.xy *= mix (m.bump*1.3, 1.0, real);
    }
    tn.xy = clamp (tn.xy, -0.92, 0.92);
    tn.z = sqrt (max (0.05, 1-dot (tn.xy, tn.xy)));
    N = normalize (T*tn.x + B*tn.y + N*tn.z);

    float3 dn = fwidth (N);
    rough = sqrt (saturate (rough*rough+min (0.35*dot (dn, dn), 0.3)));
    float em = kind == K_SPRITE ? in.glow*2.5 : n.a*m.emissive;
    o.albedo = float4 (c.rgb, saturate (em/8));
    o.normal = float4 (N, clamp (rough, 0.06, 1.0));
    o.mat = float4 (metal, in.light, float (kind)/8.0, cavity);
    return o;
}

// Without discard the GPU skips everything that ends up hidden.
fragment GOut gsolid (GV in [[stage_in]], constant hdframe_t& f [[buffer(1)]],
	constant hdmaterial_t& m [[buffer(2)]],
	texture2d<float> alb [[texture(0)]], texture2d<float> nrm [[texture(1)]],
	texture2d_array<float> det [[texture(2)]],
	texture2d_array<float> photo [[texture(3)]], texture2d_array<float> relief [[texture(4)]])
{ return surface<false> (in, f, m, alb, nrm, det, photo, relief); }
fragment GOut gholes (GV in [[stage_in]], constant hdframe_t& f [[buffer(1)]],
	constant hdmaterial_t& m [[buffer(2)]],
	texture2d<float> alb [[texture(0)]], texture2d<float> nrm [[texture(1)]],
	texture2d_array<float> det [[texture(2)]],
	texture2d_array<float> photo [[texture(3)]], texture2d_array<float> relief [[texture(4)]])
{ return surface<true> (in, f, m, alb, nrm, det, photo, relief); }

// ---------------------------------------------------------- skinned creatures

struct SVert { packed_float3 pos, n; packed_float4 t; packed_float2 uv; uchar4 bone; uchar4 weight; };

static float3x4 bones (constant SVert& v, constant float4* pal)
{
    float3x4 m = float3x4 (0);
    float4 w = float4 (v.weight)/255;
    for (int i=0 ; i<4 ; i++)
    {
	uint b = uint (v.bone[i])*3;
	m[0] += pal[b]*w[i]; m[1] += pal[b+1]*w[i]; m[2] += pal[b+2]*w[i];
    }
    return m;
}

vertex GV mvert (uint i [[vertex_id]], constant SVert* v [[buffer(0)]], constant hdframe_t& f [[buffer(1)]],
	constant float4* pal [[buffer(2)]])
{
    GV o;
    float3x4 m = bones (v[i], pal);
    float4 p = float4 (float3 (v[i].pos), 1), n = float4 (float3 (v[i].n), 0), t = float4 (float4 (v[i].t).xyz, 0);
    o.wpos = float3 (dot (m[0], p), dot (m[1], p), dot (m[2], p));
    o.n = float3 (dot (m[0], n), dot (m[1], n), dot (m[2], n));
    o.t = float3 (dot (m[0], t), dot (m[1], t), dot (m[2], t));
    o.pos = f.viewproj*float4 (o.wpos, 1);
    o.uv = v[i].uv;
    o.light = 0; o.glow = float4 (v[i].t).w; o.alpha = 1;
    return o;
}

vertex float4 msvert (uint i [[vertex_id]], constant SVert* v [[buffer(0)]], constant hdframe_t& f [[buffer(1)]],
	constant float4* pal [[buffer(2)]]) 
{
    float3x4 m = bones (v[i], pal);
    float4 p = float4 (float3 (v[i].pos), 1);
    return f.sunmat*float4 (dot (m[0], p), dot (m[1], p), dot (m[2], p), 1);
}

static GOut skinned (GV in, constant hdskin_t& s, texture2d<float> alb, texture2d<float> nrm,
	texture2d<float> spc, texture2d<float> glw)
{
    GOut o;
    float3 N = normalize (in.n), T = normalize (in.t), B = cross (N, T)*in.glow;
    float3 c = alb.sample (rep, in.uv).rgb*s.tint.rgb;
    float2 q = nrm.sample (rep, in.uv).xy*2-1;
    float g = dot (spc.sample (rep, in.uv).rgb, float3 (0.33));
    N = normalize (T*q.x + B*q.y + N*sqrt (max (0.05, 1-dot (q, q))));
    float e = dot (glw.sample (rep, in.uv).rgb, float3 (0.33));
    o.albedo = float4 (mix (c, max (c, glw.sample (rep, in.uv).rgb), saturate (e*4)), saturate (e*s.tint.w/8));
    o.normal = float4 (N, clamp (s.rough-g*0.5, 0.22, 1.0));
    o.mat = float4 (g*0.25, s.light, K_MODEL/8.0, 1);
    if (s.gun > 1.5)
    {
	float3 r = spc.sample (rep, in.uv).rgb;
	o.normal.w = clamp (r.g, 0.2, 1.0);
	o.mat.x = r.b*0.8;
	o.mat.w = r.r;
    }
    return o;
}
fragment GOut mfrag (GV in [[stage_in]], constant hdskin_t& s [[buffer(2)]],
	texture2d<float> alb [[texture(0)]], texture2d<float> nrm [[texture(1)]],
	texture2d<float> spc [[texture(2)]], texture2d<float> glw [[texture(3)]])
{ return skinned (in, s, alb, nrm, spc, glw); }
fragment GOut mghost (GV in [[stage_in]], constant hdframe_t& f [[buffer(1)]], constant hdskin_t& s [[buffer(2)]],
	texture2d<float> alb [[texture(0)]], texture2d<float> nrm [[texture(1)]],
	texture2d<float> spc [[texture(2)]], texture2d<float> glw [[texture(3)]])
{
    if (ign (in.pos.xy, f.jitter.w) > s.alpha) discard_fragment ();
    return skinned (in, s, alb, nrm, spc, glw);
}

fragment float4 blobfrag (GV in [[stage_in]])
{
    float r = saturate (1-length (in.uv));
    return float4 (0, 0, 0, in.alpha*r*r*(3-2*r));
}

// ----------------------------------------------------------------- sun shadow

vertex GV svert (uint i [[vertex_id]], constant Vert* v [[buffer(0)]], constant hdframe_t& f [[buffer(1)]])
{
    GV o = {};
    o.pos = f.sunmat*float4 (float3 (v[i].pos), 1);
    o.uv = v[i].uv;
    return o;
}
fragment void sfrag (GV in [[stage_in]], texture2d<float> alb [[texture(0)]])
{
    if (alb.sample (rep, in.uv).a < 0.5)
	discard_fragment ();
}

// ------------------------------------------------------------------- lighting

struct FV { float4 pos [[position]]; float2 uv; };
vertex FV fsvert (uint i [[vertex_id]])
{
    float2 p = float2 ((i << 1) & 2, i & 2);
    FV v; v.pos = float4 (p.x*2-1, 1-p.y*2, 0, 1); v.uv = p;
    return v;
}

static float3 ray (constant hdframe_t& f, float2 uv)
{
    float2 q = float2 (uv.x*2-1, 1-uv.y*2) - f.jitter.xy;
    return f.fwd.xyz + f.right.xyz*q.x*f.right.w + f.up.xyz*q.y*f.up.w;
}

static float3 skycol (constant hdframe_t& f, float3 d)
{
    float h = max (d.z, 0.0);
    float3 tint = f.skycolor.rgb;
    float3 base = mix (tint*0.55+0.06, tint*float3 (0.10,0.13,0.2)+float3 (0.008,0.012,0.03), pow (h, 0.45));
    float s = max (dot (d, f.sundir.xyz), 0.0);
    base += f.suncolor.rgb*(0.10*pow (s, 6.0)+0.35*pow (s, 60.0));
    base += f.suncolor.rgb*9*smoothstep (0.9991, 0.9995, s);
    float2 p = d.xy/(h+0.18);
    float2 st = d.xy/(h+0.6)*260;
    float star = hash (floor (st));
    base += step (0.9965, star)*0.7*smoothstep (0.5, 0.1, length (fract (st)-0.5))*h;
    float t = f.jitter.z*0.012;
    float w = fbm (p*1.1+t, 4);
    float cl = fbm (p*1.7+w*1.6+t*1.7, 6);
    float lit = fbm (p*1.7+w*1.6+t*1.7+f.sundir.xy*0.16, 5);
    float cover = smoothstep (0.36, 0.72, cl);
    float edge = saturate (0.55+(cl-lit)*3.5);
    float3 cc = mix (tint*0.05+0.01, tint*0.75+f.suncolor.rgb*0.22, edge*edge);
    cc += f.suncolor.rgb*pow (s, 12.0)*0.6*(1-cover*0.7);
    return mix (base, cc, cover*smoothstep (-0.02, 0.22, d.z));
}

static float wallshadow (texture2d<float> rows, uint l, float2 d, float dist)
{
    // Inverse of the diamond angle used when the row was made; d points
    // from the light to the surface.
    float p = d.x/(abs (d.x)+abs (d.y)+1e-5);
    float u = (d.y >= 0 ? (1-p)*0.25 : (3+p)*0.25)*HD_SHADOWBINS-0.5;
    float fl = floor (u), k = u-fl, s = 0;
    float bias = 3+dist*0.02;
    int i = int (fl);
    float4 q;
    for (int j=0 ; j<4 ; j++)
	q[j] = rows.read (uint2 (uint (i-1+j) & (HD_SHADOWBINS-1), l)).r+bias > dist ? 1 : 0;
    s = mix (q[0]+q[1]+q[2], q[1]+q[2]+q[3], k)/3;
    return s;
}

static float wallshadow1 (texture2d<float> rows, uint l, float2 d, float dist)
{
    float p = d.x/(abs (d.x)+abs (d.y)+1e-5);
    float u = (d.y >= 0 ? (1-p)*0.25 : (3+p)*0.25)*HD_SHADOWBINS;
    return rows.read (uint2 (uint (u) & (HD_SHADOWBINS-1), l)).r > dist ? 1 : 0;
}

static float falloff (float d, float r)
{
    float x = d/r, w = saturate (1-x*x*x*x);
    return w*w/(1+20*x*x);
}

static float3 brdf (float3 alb, float3 F0, float rough, float metal, float3 N, float3 V, float3 L)
{
    float nl = saturate (dot (N, L));
    if (nl <= 0) return 0;
    float3 H = normalize (L+V);
    float nh = saturate (dot (N, H)), nv = saturate (dot (N, V))+0.05, vh = saturate (dot (V, H));
    float a = rough*rough, a2 = max (a*a, 0.002);
    float d = nh*nh*(a2-1)+1;
    float D = a2/(M_PI_F*d*d);
    float k = (rough+1)*(rough+1)/8;
    float G = 1/((nl*(1-k)+k)*(nv*(1-k)+k)*4);
    float3 F = F0+(1-F0)*pow (1-vh, 5.0);
    return (alb*(1-metal) + min (D*G, 5.0)*F*1.4)*nl;
}

static float sunshadow (constant hdframe_t& f, depth2d<float> sm, float3 p, float rot)
{
    float4 q = f.sunmat*float4 (p, 1);
    float2 uv = float2 (q.x*0.5+0.5, 0.5-q.y*0.5);
    if (any (uv < 0.01) || any (uv > 0.99)) return 1;
    float s = 0;
    for (int i=0 ; i<6 ; i++)
    {
	float a = (i+rot)*2.399963, r = sqrt ((i+0.5)/6)*2.2/2048;
	s += sm.sample_compare (cmp, uv+float2 (cos (a), sin (a))*r, q.z-0.0011);
    }
    return s/6;
}

fragment float4 lightfrag (FV in [[stage_in]], constant hdframe_t& f [[buffer(1)]],
	constant hdlight_t* lights [[buffer(2)]],
	texture2d<float> ga [[texture(0)]], texture2d<float> gn [[texture(1)]],
	texture2d<float> gm [[texture(2)]], depth2d<float> gd [[texture(3)]],
	texture2d<float> rows [[texture(4)]], depth2d<float> sm [[texture(5)]],
	constant uint* tiles [[buffer(3)]])
{
    uint2 px = uint2 (in.pos.xy);
    float dep = gd.read (px);
    float3 r = ray (f, in.uv);
    float4 mat = gm.read (px);
    int kind = int (mat.z*8+0.5);
    if (dep <= 0)
	return float4 (f.fogcolor.rgb*0.3, 1);
    if (kind == K_SKY)
	return float4 (skycol (f, normalize (r)), 1);

    float vz = 1/dep;
    float3 P = f.cam.xyz+r*vz, V = normalize (-r);
    float4 a = ga.read (px), n = gn.read (px);
    float3 N = normalize (n.xyz);
    float rough = n.w, metal = mat.x, L0 = mat.y;
    float3 F0 = mix (float3 (0.04), a.rgb*1.3, metal);
    float rnd = ign (in.pos.xy, f.jitter.w);

    // Ambient occlusion from the depth buffer.
    float occ = 0;
    bool weapon = vz < 10;
    if (!weapon)
    {
	float rad = clamp (26*f.size.y/(2*f.up.w*vz), 3.0, 90.0);
	for (int i=0 ; i<8 ; i++)
	{
	    float an = (i+rnd)*2.399963, rr = rad*sqrt ((i+rnd)/8);
	    float2 uv2 = in.uv+float2 (cos (an), sin (an))*rr*f.size.zw;
	    float d2 = gd.sample (pnt, uv2);
	    if (d2 <= 0) continue;
	    float z2 = 1/d2;
	    if (z2 < 10) continue;
	    float3 v = f.cam.xyz+ray (f, uv2)*z2-P;
	    float vv = dot (v, v);
	    occ += saturate (dot (v, N)/sqrt (vv+1e-3)-0.12)*saturate (1-vv/2600);
	}
    }
    float ao = saturate (1-occ*0.30)*mat.w;
    ao *= ao;

    if (f.flags.z > 0.5) L0 = max (L0, 0.9);
    float3 amb = L0*L0*mix (float3 (0.20,0.215,0.26), float3 (0.33,0.34,0.38), N.z*0.5+0.5)+0.008;
    amb += f.skycolor.rgb*0.05*L0*saturate (N.z);
    float3 col = amb*a.rgb*ao*(1-metal*0.45);
    col += amb*F0*ao*(1-rough)*0.8;

    // Sun or moon.
    if (f.suncolor.w > 0.5)
    {
	float nl = dot (N, f.sundir.xyz);
	if (nl > 0)
	{
	    float s = sunshadow (f, sm, P+N*2.5, rnd*6.0);
	    if (s > 0)
		col += brdf (a.rgb, F0, rough, metal, N, V, f.sundir.xyz)*f.suncolor.rgb*s*1.9;
	}
    }

    uint2 tl = min (uint2 (in.uv*float2 (HD_TILESX, HD_TILESY)), uint2 (HD_TILESX-1, HD_TILESY-1));
    constant uint* mask = tiles+(tl.y*HD_TILESX+tl.x)*3;
    for (int w=0 ; w<3 ; w++)
    for (uint bits = mask[w] ; bits ; bits &= bits-1)
    {
	int i = w*32+int (ctz (bits));
	float3 d = lights[i].pos.xyz-P;
	float dd = dot (d, d), R = lights[i].pos.w;
	if (dd > R*R) continue;
	float dist = sqrt (dd);
	float3 L = d/max (dist, 0.01);
	if (kind == K_SPRITE)
	    L = normalize (L+V*0.45);	// flat pictures: let light wrap around
	if (dot (N, L) <= 0) continue;
	float s = weapon ? 1 : wallshadow (rows, uint (i), -d.xy, length (d.xy));
	if (s <= 0) continue;
	col += brdf (a.rgb, F0, max (rough, weapon ? 0.5 : 0.12), metal, N, V, L)*lights[i].color.rgb
	    *(falloff (dist, R)*s*(weapon ? 0.75 : 1.9))*mix (ao, 1.0, 0.5);
    }
    // Rim of sky or room light on characters.
    if (kind == K_SPRITE || kind == K_MODEL)
	col += a.rgb*pow (1-saturate (dot (N, V)), 3.0)*(L0*0.5);

    col += a.rgb*a.w*8;
    return float4 (min (col, 60.0), 1);
}

// -------------------------------------------------------------- volumetric fog

fragment float4 volfrag (FV in [[stage_in]], constant hdframe_t& f [[buffer(1)]],
	constant hdlight_t* lights [[buffer(2)]], depth2d<float> gd [[texture(3)]],
	texture2d<float> rows [[texture(4)]], depth2d<float> sm [[texture(5)]])
{
    float dep = gd.sample (pnt, in.uv);
    float3 r = ray (f, in.uv);
    float len = length (r);
    float maxd = min (dep > 0 ? len/dep : 2400.0, 1700.0);
    float3 d = r/len;
    float j = ign (in.pos.xy, f.jitter.w);
    float3 sum = 0;
    float trans = 1;
    const int N = 12;
    int nl = min (int (f.flags.x), 16);
    float mu = saturate (dot (d, f.sundir.xyz));
    float phase = 0.25+1.6*pow (mu, 5.0);
    float prev = 0;
    for (int i=0 ; i<N ; i++)
    {
	float x = (i+j)/N;
	float t = x*x*maxd, dt = t-prev;
	prev = t;
	float3 p = f.cam.xyz+d*t;
	float dens = 0.00005*(0.55+0.9*noise (p.xy*0.012+p.z*0.02+f.jitter.z*0.11));
	float3 s = f.fogcolor.rgb;
	if (f.suncolor.w > 0.5)
	{
	    float4 q = f.sunmat*float4 (p, 1);
	    float2 uv = float2 (q.x*0.5+0.5, 0.5-q.y*0.5);
	    if (all (uv > 0) && all (uv < 1))
		s += f.suncolor.rgb*sm.sample_compare (cmp, uv, q.z-0.001)*phase*1.5;
	}
	for (int k=0 ; k<nl ; k++)
	{
	    float3 e = lights[k].pos.xyz-p;
	    float dd = dot (e, e), R = lights[k].pos.w;
	    if (dd > R*R) continue;
	    s += lights[k].color.rgb*falloff (sqrt (dd), R)*1.7
		*wallshadow1 (rows, uint (k), -e.xy, length (e.xy));
	}
	sum += s*trans*dens*dt;
	trans *= exp (-dens*dt);
    }
    return float4 (sum, trans);
}

// Reflections on smooth floors and liquids, then the fog.
fragment float4 compfrag (FV in [[stage_in]], constant hdframe_t& f [[buffer(1)]],
	texture2d<float> ga [[texture(0)]], texture2d<float> gn [[texture(1)]],
	texture2d<float> gm [[texture(2)]], depth2d<float> gd [[texture(3)]],
	texture2d<float> lit [[texture(4)]], texture2d<float> vol [[texture(5)]])
{
    uint2 px = uint2 (in.pos.xy);
    float3 col = lit.read (px).rgb;
    float dep = gd.read (px);
    float4 mat = gm.read (px);
    int kind = int (mat.z*8+0.5);
    float vz = 1/max (dep, 1e-6);

    if (dep > 0 && kind != K_SKY && kind != K_SPRITE && kind != K_MODEL)
    {
	float4 n = gn.read (px);
	float gloss = saturate (1.15-n.w*1.7);
	if (n.z < 0.5) gloss *= 0.5;
	if (gloss > 0.03)
	{
	    float3 r = ray (f, in.uv), P = f.cam.xyz+r*vz, V = normalize (r);
	    float3 N = normalize (n.xyz);
	    if (kind != K_LIQUID)	// fine grain would only make noise
		N = normalize (N+(abs (N.z) > 0.6 ? float3 (0,0,sign (N.z)*3) : float3 (0)));
	    float3 R = reflect (V, N);
	    float fr = 0.05+0.95*pow (1-saturate (dot (-V, N)), 4.0);
	    float3 al = ga.read (px).rgb;
	    float3 F = mix (float3 (fr), max (al, float3 (fr)), mat.x);
	    float j = ign (in.pos.xy+31, f.jitter.w);
	    float3 hit = kind == K_LIQUID ? f.fogcolor.rgb*2 : float3 (0);
	    float conf = kind == K_LIQUID ? 0.6 : 0;
	    float t = 3, last = 0;
	    for (int i=0 ; i<26 ; i++)
	    {
		float3 q = P+R*(t*(0.93+0.14*j))-f.cam.xyz;
		float z = dot (q, f.fwd.xyz);
		if (z < 11) break;
		float2 s = float2 (dot (q, f.right.xyz)/(z*f.right.w), dot (q, f.up.xyz)/(z*f.up.w))+f.jitter.xy;
		s = float2 (s.x*0.5+0.5, 0.5-s.y*0.5);
		if (any (s < 0) || any (s > 1)) break;
		float d2 = gd.sample (pnt, s), z2 = d2 > 0 ? 1/d2 : 1e6;
		if (z2 < z-0.5 && z2 > z-8-(t-last)*1.5 && z2 > 10)
		{
		    float2 e = smoothstep (0.0, 0.12, s)*smoothstep (0.0, 0.12, 1-s);
		    hit = min (lit.sample (cla, s).rgb, 2.5);
		    conf = e.x*e.y;
		    break;
		}
		last = t;
		t *= 1.24;
	    }
	    col = mix (col, col*(1-fr*gloss*0.6)+hit*F*2.2, conf*gloss);
	}
    }
    // Upsample the fog without bleeding over edges.
    float4 v = 0;
    float ws = 0;
    float2 vs = float2 (vol.get_width (), vol.get_height ());
    for (int i=0 ; i<4 ; i++)
    {
	float2 o = (float2 (i&1, i>>1)-0.5)*1.4/vs;
	float d2 = gd.sample (pnt, in.uv+o);
	float w = 1/(0.02+abs (d2-dep)/max (dep, 1e-5));
	v += vol.sample (cla, in.uv+o)*w;
	ws += w;
    }
    v /= ws;
    if (kind == K_SKY)
	v = mix (float4 (0,0,0,1), v, 0.7);
    return float4 (col*v.a+v.rgb, 1);
}

// ------------------------------------------------------------------ particles

struct PV { float4 pos [[position]]; float4 color; float2 uv; float seed; };
vertex PV pvert (uint i [[vertex_id]], constant PVert* v [[buffer(0)]], constant hdframe_t& f [[buffer(1)]])
{
    PV o;
    o.pos = f.viewproj*float4 (float3 (v[i].pos), 1);
    o.color = v[i].color; o.uv = v[i].uv; o.seed = v[i].seed;
    return o;
}
fragment float4 pfrag (PV in [[stage_in]], constant hdframe_t& f [[buffer(1)]], depth2d<float> gd [[texture(3)]])
{
    float dep = gd.read (uint2 (in.pos.xy));
    if (dep > in.pos.z) discard_fragment ();
    float a = saturate (1-dot (in.uv, in.uv));
    if (in.seed > 0)
    {
	// Billows: the edge is eaten away by moving noise.
	float2 p = in.uv*1.7+float2 (in.seed*7.3, in.seed*3.1-f.jitter.z*0.5);
	float n = noise (p*1.6)*0.62+noise (p*3.9+5.2)*0.38;
	a = smoothstep (0.05, 0.75, a*1.5-n*0.95);
	float z = 1/in.pos.z;
	if (z > 12)	// no hard line where it meets the walls
	    a *= saturate ((1/max (dep, 1e-6)-z)/9);
	return float4 (in.color.rgb*a, in.color.a*a);
    }
    return float4 (in.color.rgb*(in.color.a > 0 ? a : a*a), in.color.a*a);
}

// ------------------------------------------------------------------- temporal

fragment float4 taafrag (FV in [[stage_in]], constant hdframe_t& f [[buffer(1)]],
	texture2d<float> cur [[texture(0)]], texture2d<float> hist [[texture(1)]],
	depth2d<float> gd [[texture(3)]])
{
    int2 px = int2 (in.pos.xy), hi = int2 (f.size.xy)-1;
    float3 c = cur.read (uint2 (px)).rgb, m1 = 0, m2 = 0;
    float dep = 0;
    #define TM(x) ((x)/(1+max3 ((x).r,(x).g,(x).b)))
    #define UT(x) ((x)/max (1-max3 ((x).r,(x).g,(x).b), 1e-3))
    c = TM (c);
    for (int y=-1 ; y<=1 ; y++)
	for (int x=-1 ; x<=1 ; x++)
	{
	    uint2 q = uint2 (clamp (px+int2 (x,y), int2 (0), hi));
	    float3 s = cur.read (q).rgb;
	    s = TM (s);
	    m1 += s; m2 += s*s;
	    dep = max (dep, gd.read (q));
	}
    float gun = gd.read (uint2 (px)) >= 0.1 ? 1 : 0;	// kept in alpha
    if (f.flags.w < 0.5)
	return float4 (UT (c), gun);
    m1 /= 9;
    float3 sd = sqrt (max (m2/9-m1*m1, 0.0));
    float2 uv = in.uv;
    if (dep < 0.1)	// the weapon stays in place on the screen
    {
	float3 P = f.cam.xyz+ray (f, in.uv)/max (dep, 1e-5);
	float4 q = f.prevviewproj*float4 (P, 1);
	uv = float2 (q.x/q.w*0.5+0.5, 0.5-q.y/q.w*0.5);
    }
    if (any (uv < 0) || any (uv > 1))
	return float4 (UT (c), gun);
    float4 past = hist.sample (cla, uv);
    if (abs (past.a-gun) > 0.4)	// the weapon was here, or has just come
	return float4 (UT (c), gun);
    float3 h = past.rgb;
    h = TM (h);
    h = clamp (h, m1-sd*1.25, m1+sd*1.25);
    float speed = length ((uv-in.uv)*f.size.xy);
    float3 o = mix (h, c, mix (0.08, 0.2, saturate (speed/20)));
    return float4 (UT (o), gun);
}

fragment float4 brightfrag (FV in [[stage_in]], constant hdframe_t& f [[buffer(1)]], texture2d<float> t [[texture(0)]])
{
    float2 e = f.size.zw;
    float3 c = 0;
    for (int i=0 ; i<4 ; i++)
	c += min (t.sample (cla, in.uv+(float2 (i&1, i>>1)*2-1)*e).rgb, 20.0);
    return float4 (c/4, 1);
}

// --------------------------------------------------------------------- output

struct fin_t { float gamma[256]; };

static float3 aces (float3 x)
{
    return saturate ((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14));
}

static float3 blur (texture2d<float> b, float2 uv, float lod)
{
    float2 e = exp2 (lod)/float2 (b.get_width (), b.get_height ())*0.75;
    float3 s = 0;
    for (int i=0 ; i<4 ; i++)
	s += b.sample (cla, uv+(float2 (i&1, i>>1)*2-1)*e, level (lod)).rgb;
    return s/4;
}

// All the bloom sizes together, and in alpha the exposure.
fragment float4 glowfrag (FV in [[stage_in]], texture2d<float> bloom [[texture(0)]])
{
    float2 uv = in.uv;
    float3 bl = 0;
    bl += blur (bloom, uv, 1)*0.30; bl += blur (bloom, uv, 2)*0.25; bl += blur (bloom, uv, 3)*0.2;
    bl += blur (bloom, uv, 4)*0.15; bl += blur (bloom, uv, 5)*0.10;
    float avg = 0;
    for (int i=0 ; i<5 ; i++)
	avg += dot (bloom.sample (cla, float2 (0.5)+0.22*float2 (i == 1 ? 1 : i == 2 ? -1 : 0, i == 3 ? 1 : i == 4 ? -1 : 0), level (6)).rgb, float3 (0.3,0.6,0.1));
    avg /= 5;
    return float4 (bl, clamp (pow (0.23/max (avg, 0.004), 0.6), 0.75, 3.6)*1.25);
}

fragment float4 finalfrag (FV in [[stage_in]], constant hdframe_t& f [[buffer(1)]],
	constant fin_t& g [[buffer(2)]],
	texture2d<float> scene [[texture(0)]], texture2d<float> bloom [[texture(1)]],
	texture2d<float> over [[texture(2)]], texture2d<float> hud [[texture(3)]],
	texture2d<float> glow [[texture(4)]])
{
    float3 c = 0;
    if (f.out.z > 0.5)
    {
	float2 uv = in.uv, e = f.size.zw;
	float2 ce = uv-0.5;
	float r2 = dot (ce, ce);
	c = scene.sample (cla, uv).rgb;
	c.r = scene.sample (cla, uv-ce*r2*0.004).r;
	c.b = scene.sample (cla, uv+ce*r2*0.004).b;
	// Sharpen, limited to the neighbourhood so nothing rings.
	float3 a = scene.sample (cla, uv+float2 (e.x,0)).rgb, b = scene.sample (cla, uv-float2 (e.x,0)).rgb;
	float3 d = scene.sample (cla, uv+float2 (0,e.y)).rgb, h = scene.sample (cla, uv-float2 (0,e.y)).rgb;
	float3 lo = min (c, min (min (a,b), min (d,h))), hi = max (c, max (max (a,b), max (d,h)));
	c = clamp (c+(c*4-a-b-d-h)*0.2, lo, hi);

	float4 gl = glow.sample (cla, uv);
	c = mix (c, gl.rgb, 0.13);
	if (f.out.w > 0.5)
	    c = blur (bloom, uv, 3)*0.6;

	// The eye adapts to the brightness of the whole picture.
	c *= gl.a;

	if (f.flags.y > 0.5)
	{
	    float l = dot (c, float3 (0.3,0.6,0.1));
	    c = mix (float3 (l), l*float3 (1.5,1.2,0.7), 0.8)*1.6;
	}
	c = aces (c);
	c = pow (c, 1/2.2);
	float l = dot (c, float3 (0.3,0.59,0.11));
	c = mix (float3 (l), c, 1.12);
	c = mix (c*float3 (0.95,0.99,1.06), c*float3 (1.04,1.0,0.95), smoothstep (0.0, 0.8, l));
	c *= 1-r2*0.75;
	c += (hash (in.pos.xy+fmod (f.jitter.w, 61.0)*7.3)-0.5)*0.022;
	// Damage and pickups: at the edges, not a flat tint.
	float3 tint = saturate (c*f.tintmul.rgb+f.tintadd.rgb);
	c = mix (c, tint, saturate (0.25+r2*2.6));
    }
    float4 o = over.sample (cla, in.uv);
    c = mix (c, o.rgb/max (o.a, 0.01), o.a);
    if (f.out.z > 0.5 && f.out.w < 0.5)
    {
	float4 h = hud.sample (cla, in.uv);
	c = c*(1-h.a)+h.rgb;
    }
    c = saturate (c)*255;
    uint3 a = uint3 (c), b = min (a+1, 255u);
    return float4 (mix (float3 (g.gamma[a.r],g.gamma[a.g],g.gamma[a.b]),
			float3 (g.gamma[b.r],g.gamma[b.g],g.gamma[b.b]), c-floor (c)), 1);
}
