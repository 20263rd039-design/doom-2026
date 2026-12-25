// Fire, smoke and balls of energy, in place of the flat pictures.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "doomdef.h"
#include "doomstat.h"
#include "p_local.h"
#include "r_local.h"
#include "info.h"
#include "hd.h"

#define ZS	1.2f
#define U(f)	((f)/65536.0f)

typedef struct { float p[3], axis[3], w, h, rgb[3], a, seed; } quad_t;
#define MAXQUADS 2600
static quad_t	quads[MAXQUADS];
static int	numquads;

typedef struct { float p[3], v[3], life, max, size, grow, rgb[3], a, seed; int fire; } puff_t;
#define MAXPUFFS 900
static puff_t	puffs[MAXPUFFS];
static int	numpuffs;

static float	cam[3], right[3], upv[3], dt, now;

static float rnd (void) { return (rand () & 32767)/32767.0f; }
static float frac (float x) { return x-floorf (x); }

static void HD_Blob (float x, float y, float z, float size, float r, float g, float b, float a, float seed)
{
    quad_t*	q;
    float	dx = x-cam[0], dy = y-cam[1], dz = z-cam[2];

    if (numquads == MAXQUADS || dx*dx+dy*dy+dz*dz < size*size*1.5f+60)
	return;
    q = &quads[numquads++];
    memset (q, 0, sizeof(*q));
    q->p[0] = x; q->p[1] = y; q->p[2] = z;
    q->w = q->h = size;
    q->rgb[0] = r; q->rgb[1] = g; q->rgb[2] = b;
    q->a = a; q->seed = seed;
}

static void HD_Streak (const float* p, const float* q, float w, float r, float g, float b)
{
    float	d[3], l;
    int		i, n = numquads;

    for (i=0 ; i<3 ; i++) d[i] = q[i]-p[i];
    l = sqrtf (d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
    if (l < 1e-3f)
	return;
    HD_Blob ((p[0]+q[0])/2, (p[1]+q[1])/2, (p[2]+q[2])/2, w, r, g, b, 0, 0);
    if (numquads == n)
	return;
    for (i=0 ; i<3 ; i++) quads[n].axis[i] = d[i]/l;
    quads[n].h = l/2+w;
}

static void HD_Puff (int fire, float x, float y, float z, float speed, float size, float grow, float life, const float* rgb, float a)
{
    puff_t*	p;
    float	an = rnd ()*6.2832f, e = rnd ()*2-1, c = sqrtf (1-e*e);

    if (numpuffs == MAXPUFFS)
	return;
    p = &puffs[numpuffs++];
    p->fire = fire;
    p->p[0] = x; p->p[1] = y; p->p[2] = z;
    p->v[0] = cosf (an)*c*speed; p->v[1] = sinf (an)*c*speed; p->v[2] = e*speed+(fire ? 0 : 14);
    p->life = p->max = life*(.7f+rnd ()*.6f);
    p->size = size*(.7f+rnd ()*.6f); p->grow = grow;
    p->rgb[0] = rgb[0]; p->rgb[1] = rgb[1]; p->rgb[2] = rgb[2];
    p->a = a;
    p->seed = 1+rnd ()*60;
}

void HD_Explosion (float x, float y, float z, float size)
{
    static const float	hot[3] = { 9, 3.6f, .9f }, smoke[3] = { .035f, .032f, .03f };
    int			i;

    for (i=0 ; i<22 ; i++)
	HD_Puff (1, x, y, z, size*(1+rnd ()*2.6f), size*.36f, 1.5f, .42f, hot, .35f);
    for (i=0 ; i<16 ; i++)
    {
	float a = rnd ()*6.2832f, w = size*(.3f+rnd ()*.75f);
	HD_Puff (0, x+cosf (a)*w, y+sinf (a)*w, z+size*(rnd ()*1.1f-.2f), size*(.4f+rnd ()*.8f), size*.36f, 1.4f, 1.7f, smoke, .34f);
    }
}

void HD_FxBegin (const float* c, const float* r, const float* u, float step, float t)
{
    int		i, k;

    for (k=0 ; k<3 ; k++) { cam[k] = c[k]; right[k] = r[k]; upv[k] = u[k]; }
    dt = step; now = t;
    numquads = 0;
    for (i=0 ; i<numpuffs ; i++)
    {
	puff_t* p = &puffs[i];
	float	f, s, e = expf (-dt*(p->fire ? 5 : 2.2f));

	p->life -= dt;
	if (p->life <= 0)
	{
	    *p = puffs[--numpuffs];
	    i--;
	    continue;
	}
	for (k=0 ; k<3 ; k++) { p->p[k] += p->v[k]*dt; p->v[k] *= e; }
	if (!p->fire) p->p[2] += 9*dt;
	f = p->life/p->max;
	s = p->size*(1+p->grow*(1-f*f));
	if (p->fire)
	    HD_Blob (p->p[0], p->p[1], p->p[2], s, p->rgb[0]*f*f, p->rgb[1]*f*f*f, p->rgb[2]*f*f*f*f, p->a*f, p->seed);
	else
	{
	    float a = (1-f)*3.2f-.12f, h;	// lit from inside at first
	    a = p->a*f*(a < 0 ? 0 : a > 1 ? 1 : a);
	    h = f > .72f ? (f-.72f)*2.2f : 0;
	    HD_Blob (p->p[0], p->p[1], p->p[2], s, (p->rgb[0]+h)*a, (p->rgb[1]+h*.36f)*a, (p->rgb[2]+h*.1f)*a, a, p->seed);
	}
    }
}

int HD_FxQuads (hdpvert_t* out, int max)
{
    static const signed char	cs[6][2] = { {-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1} };
    int				i, k, c, n = 0;

    for (i=0 ; i<numquads && n+6 <= max ; i++)
    {
	quad_t*	q = &quads[i];
	float	x[3], y[3];

	if (q->axis[0] || q->axis[1] || q->axis[2])
	{
	    float d[3], *a = q->axis, m;
	    for (c=0 ; c<3 ; c++) d[c] = q->p[c]-cam[c];
	    x[0] = a[1]*d[2]-a[2]*d[1]; x[1] = a[2]*d[0]-a[0]*d[2]; x[2] = a[0]*d[1]-a[1]*d[0];
	    m = sqrtf (x[0]*x[0]+x[1]*x[1]+x[2]*x[2])+1e-4f;
	    for (c=0 ; c<3 ; c++) { x[c] /= m; y[c] = a[c]; }
	}
	else
	    for (c=0 ; c<3 ; c++) { x[c] = right[c]; y[c] = upv[c]; }
	for (k=0 ; k<6 ; k++)
	{
	    hdpvert_t* v = &out[n++];
	    for (c=0 ; c<3 ; c++)
	    {
		v->pos[c] = q->p[c]+x[c]*cs[k][0]*q->w+y[c]*cs[k][1]*q->h;
		v->color[c] = q->rgb[c];
	    }
	    v->color[3] = q->a;
	    v->uv[0] = cs[k][0]; v->uv[1] = cs[k][1];
	    v->seed = q->seed;
	}
    }
    return n;
}

// type, color, size, 1: a rocket, 2: arcs around it
static const struct { int type; float r, g, b, size; int kind; } shots[] =
{
    { MT_TROOPSHOT, 1, .42, .1, 7, 0 }, { MT_HEADSHOT, 1, .22, .5, 8, 0 }, { MT_BRUISERSHOT, .3, 1, .18, 8, 0 },
    { MT_PLASMA, .22, .5, 1, 5.5, 0 }, { MT_ARACHPLAZ, .6, 1, .15, 6, 0 }, { MT_FATSHOT, 1, .5, .15, 9, 0 },
    { MT_BFG, .25, 1, .3, 17, 2 }, { MT_ROCKET, 1, .55, .18, 7, 1 }, { MT_TRACER, 1, .5, .2, 5, 1 },
    { MT_SPAWNSHOT, 1, .5, .3, 9, 0 }, { MT_EXTRABFG, .25, 1, .3, 14, 3 },
    { MT_TFOG, .3, 1, .4, 22, 4 }, { MT_IFOG, .3, 1, .4, 12, 4 },
};

int HD_Effect (void* m, float x, float y, float z, float light)
{
    mobj_t*	mo = m;
    float	id = ((size_t)mo>>5&255)*.37f, s, r, g, b, p, d[3], v, q[3];
    int		i, k, in;

    if (mo->type == MT_BARREL)
    {
	// Shakes red hot, then is gone; the blast itself comes from the game.
	static const float fwd[3] = { 0, 0, 0 };
	p = HD_Progress (mo, mo->info->deathstate, &in);
	if (in)
	{
	    if (p*35 < 15)
	    {
		HD_Static (SPR_BAR1, mo, p*35/15, light, cam, fwd);
		for (i=0 ; i<3 ; i++)
		    HD_Blob (x+sinf (now*31+i*2)*7, y+cosf (now*27+i*2)*7, z+38+i*4, 6+p*16, 5, 1.8f, .3f, .1f, 1+i+id);
	    }
	    return 2;
	}
	return 0;
    }
    if (mo->sprite == SPR_FCAN)
    {
	for (i=0 ; i<9 ; i++)
	{
	    float f = frac (now*(.9f+i*.07f)+i*.37f+id);
	    s = (1-f)*8+2.5f;
	    HD_Blob (x+sinf (now*3+i*2.1f+id)*(2+f*4), y+cosf (now*2.7f+i*1.7f)*(2+f*4), z+34+f*34, s,
		     5.5f*(1-f), 2.4f*(1-f)*(1-f), .5f*(1-f)*(1-f), .12f*(1-f), 1+i*3.1f+id);
	}
	return 0;
    }
    // Torches and candles: height and size of the flame, and its color.
    {
	static const struct { int sprite; float z, size, r, g, b; int n; } fires[] =
	{
	    { SPR_TRED, 62, 8, 5.5f, 2.2f, .5f, 9 }, { SPR_TGRN, 62, 8, .8f, 5, 1, 9 }, { SPR_TBLU, 62, 8, .7f, 1.8f, 6, 9 },
	    { SPR_SMRT, 34, 7.5f, 5.5f, 2.2f, .5f, 8 }, { SPR_SMGT, 34, 7.5f, .8f, 5, 1, 8 }, { SPR_SMBT, 34, 7.5f, .7f, 1.8f, 6, 8 },
	    { SPR_CAND, 14, 1.6f, 6, 3, .8f, 3 }, { SPR_FSKU, 22, 7, 5.5f, 2.2f, .5f, 7 },
	};
	int j;
	for (j=0 ; j<sizeof(fires)/sizeof(fires[0]) ; j++)
	    if (fires[j].sprite == (int)mo->sprite)
	    {
		s = fires[j].size;
		for (i=0 ; i<fires[j].n ; i++)
		{
		    float f = frac (now*(1.05f+i*.06f)+i*.37f+id), w = 1-f;
		    HD_Blob (x+sinf (now*3+i*2.1f+id)*s*.35f*(f+.3f), y+cosf (now*2.7f+i*1.7f)*s*.35f*(f+.3f), z+fires[j].z+f*s*3.6f, w*s*.85f+s*.22f,
			     fires[j].r*w, fires[j].g*w*w, fires[j].b*w*w, .1f*w, 1+i*3.1f+id);
		}
		return 0;
	    }
	if (mo->sprite == SPR_CBRA)
	{
	    float yaw2 = ((size_t)mo>>5&63)*.0982f;
	    for (i=0 ; i<5 ; i++)
	    {
		float a = yaw2+i*1.5708f, w = i < 4 ? 12.4f : 0, fl = .85f+.15f*sinf (now*13+i*2.3f+id);
		HD_Blob (x+cosf (a)*w, y+sinf (a)*w, z+(i < 4 ? 60.5f : 67), 1.5f*fl, 7*fl, 3.4f*fl, .9f, .05f, 0);
		HD_Blob (x+cosf (a)*w, y+sinf (a)*w, z+(i < 4 ? 62.5f : 69), 1, 6*fl, 2.4f*fl, .5f, .05f, 0);
	    }
	    return 0;
	}
    }
    if (mo->type == MT_SKULL || mo->type == MT_PAIN)
    {
	float vx = -U(mo->momx), vy = -U(mo->momy), n = sqrtf (vx*vx+vy*vy), c = cosf (mo->angle*(float)(M_PI/2147483648.0)), sn = sinf (mo->angle*(float)(M_PI/2147483648.0));
	p = HD_Progress (mo, mo->info->deathstate, &in);
	if (in)
	{
	    // Bursts in flames.
	    s = mo->type == MT_PAIN ? 30 : 13;
	    v = 1-p;
	    for (i=0 ; i<12 ; i++)
	    {
		float a = i*2.4f+id, el = frac (i*.37f+id)*2-1, w = s*(.3f+1.5f*sqrtf (p));
		HD_Blob (x+cosf (a)*w*sqrtf (1-el*el), y+sinf (a)*w*sqrtf (1-el*el), z+s+el*w, s*(.5f+p*.7f), 7*v*v, 2.8f*v*v*v, .6f*v*v*v, .3f*v, 1+i*2.7f+id);
	    }
	    return 2;
	}
	if (mo->type == MT_SKULL)
	    for (i=0 ; i<9 ; i++)
	    {
		float f = frac (now*(1.5f+i*.09f)+i*.29f+id), w = 1-f, back = 5+f*(n > 4 ? 34 : 13);
		HD_Blob (x-c*back*.8f+sinf (now*5+i*2)*4*f, y-sn*back*.8f+cosf (now*4+i*2)*4*f, z+22+f*(n > 4 ? 6 : 24), w*9+2, 5.5f*w, 2.1f*w*w, .45f*w*w, .1f*w, 1+i*3.3f+id);
	    }
	return 0;
    }
    if (mo->type == MT_VILE)
    {
	// He burns while he casts his spell.
	p = HD_Progress (mo, mo->info->missilestate, &in);
	if (in)
	    for (i=0 ; i<12 ; i++)
	    {
		float f = frac (now*(1.1f+i*.05f)+i*.31f), w = 1-f, a = i*2.4f+now*2;
		HD_Blob (x+cosf (a)*18*w, y+sinf (a)*18*w, z+10+f*80, 5+w*7, 5.5f*w*p, 2.4f*w*w*p, .5f*w*p, .1f*w, 1+i*2.1f);
	    }
	return 0;
    }
    if (mo->type == MT_FIRE)
    {
	p = HD_Progress (mo, mo->info->spawnstate, &in);
	for (i=0 ; i<14 ; i++)
	{
	    float f = frac (now*(1.4f+i*.06f)+i*.31f), w = 1-f, a = i*2.4f;
	    HD_Blob (x+cosf (a)*16*w, y+sinf (a)*16*w, z+f*78, 6+w*10, 6.5f*w, 2.6f*w*w, .5f*w*w, .12f*w, 1+i*2.1f+id);
	}
	return 2;
    }
    if (mo->type == MT_SMOKE)
    {
	p = HD_Progress (mo, mo->info->spawnstate, &in);
	s = .35f*(1-p);
	HD_Blob (x, y, z+4, 4+p*7, .05f*s, .05f*s, .05f*s, s, 1+id);
	return 2;
    }
    for (i=0 ; i<sizeof(shots)/sizeof(shots[0]) ; i++)
	if (shots[i].type == mo->type)
	    break;
    if (i == sizeof(shots)/sizeof(shots[0]))
	return 0;
    s = shots[i].size; r = shots[i].r; g = shots[i].g; b = shots[i].b;
    k = shots[i].kind;

    if (k == 4)
    {
	// Teleport: a spinning column of light.
	p = HD_Progress (mo, mo->info->spawnstate, &in);
	for (i=0 ; i<16 ; i++)
	{
	    float a = i*2.4f+p*9, h = frac (i*.31f+p*.8f), w = s*(.35f+.65f*p);
	    HD_Blob (x+cosf (a)*w, y+sinf (a)*w, z+6+h*s*2.6f, s*(.22f+.3f*p), r*3*(1-p), g*3*(1-p), b*3*(1-p), .1f*(1-p), 1+i+id);
	}
	HD_Blob (x, y, z+s*1.3f, s*(1.2f+p), r*.8f*(1-p), g*.8f*(1-p), b*.8f*(1-p), 0, 0);
	return 2;
    }

    z += k == 2 ? 10 : 6;
    p = HD_Progress (mo, k == 3 ? mo->info->spawnstate : mo->info->deathstate, &in);
    if (in)
    {
	if (k == 1)
	    return 2;			// its blast is already on the way
	v = 1-p;
	for (i=0 ; i<9 ; i++)
	{
	    float a = i*2.4f+id, e = frac (i*.37f+id)*2-1, w = s*(.4f+2.1f*sqrtf (p));
	    HD_Blob (x+cosf (a)*w*sqrtf (1-e*e), y+sinf (a)*w*sqrtf (1-e*e), z+e*w, s*(.7f+p*.9f),
		     r*3.2f*v*v, g*3.2f*v*v, b*3.2f*v*v, .2f*v, 1+i*2.7f+id);
	}
	HD_Blob (x, y, z, s*(1.5f+3*p), (r*2+.15f)*v*v*v, (g*2+.15f)*v*v*v, (b*2+.15f)*v*v*v, 0, 0);
	return 2;
    }

    d[0] = U(mo->momx); d[1] = U(mo->momy); d[2] = U(mo->momz)*ZS;
    v = sqrtf (d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
    if (v < .1f) { d[0] = 0; d[1] = 0; d[2] = 1; v = 1; }
    for (i=0 ; i<3 ; i++) d[i] /= v;

    if (k == 1)
    {
	static const float smoke[3] = { .05f, .048f, .045f };
	float at[3] = { x, y, z }, big = mo->type == MT_ROCKET ? 1 : .8f;
	HD_RocketModel (at, d, big, now*7+id, light, 0);
	for (i=0 ; i<6 ; i++)
	{
	    float back = (10+i*3.4f)*big, w = (3.6f-i*.42f)*big*(.85f+.3f*frac (now*23+i*.7f));
	    HD_Blob (x-d[0]*back, y-d[1]*back, z-d[2]*back, w, 9-i, 4.4f-i*.6f, 1.6f-i*.25f, .05f, 1+i*2+frac (now*3)*5);
	}
	HD_Blob (x-d[0]*10*big, y-d[1]*10*big, z-d[2]*10*big, 9*big, 2.4f, 1, .3f, 0, 0);
	for (i=0 ; i<2 ; i++)
	    if (rnd () < dt*45)
	    {
		float back = 14+rnd ()*14;
		HD_Puff (0, x-d[0]*back, y-d[1]*back, z-d[2]*back, 5, 3.4f*big, 2.6f, 1.1f, smoke, .32f);
	    }
	return 2;
    }

    HD_Blob (x, y, z, s*1.9f, r*.6f, g*.6f, b*.6f, 0, 0);
    HD_Blob (x, y, z, s*.55f, r*4+2.2f, g*4+2.2f, b*4+2.2f, 0, 0);
    for (i=0 ; i<7 ; i++)
    {
	float a = now*13+i*.9f+id, back = i*s*.42f, w = s*.16f*i*.5f, f = 1-i/8.0f;
	HD_Blob (x-d[0]*back+sinf (a)*w, y-d[1]*back+cosf (a)*w, z-d[2]*back+sinf (a*1.3f)*w, s*(1.05f-i*.09f),
		 r*2.6f*f*f, g*2.6f*f*f, b*2.6f*f*f, .18f*f, 1+i*1.9f+id);
    }
    if (k == 2)
	for (i=0 ; i<7 ; i++)
	{
	    // Crackling arcs that jump to a new place many times a second.
	    float a = floorf (now*22+i*.4f)*2.39f+i*1.7f, e = sinf (a*3.7f+i), w = s*1.35f, c = sqrtf (1-e*e), h[3];
	    q[0] = x+cosf (a)*c*w; q[1] = y+sinf (a)*c*w; q[2] = z+e*w;
	    h[0] = x+cosf (a+.7f)*w*.9f; h[1] = y+sinf (a+.7f)*w*.9f; h[2] = z+e*w*.3f;
	    HD_Streak (q, h, .6f, 2.5f, 9, 3.5f);
	}
    return 2;
}
