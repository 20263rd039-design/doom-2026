// Replaces the flat pictures of the enemies by animated creatures. The game
// itself is untouched: poses follow the state each enemy is in.
#include <math.h>
#include <string.h>
#include <strings.h>
#include "doomdef.h"
#include "doomstat.h"
#include "d_items.h"
#include "p_local.h"
#include "r_local.h"
#include "info.h"
#include "hd.h"

#define ZS	1.2f
#define U(f)	((f)/65536.0f)

enum { A_STAND, A_WALK, A_PAIN, A_MELEE, A_MISSILE, A_DIE, A_XDIE, A_RAISE, NUMACTS };

typedef struct
{
    int		type;
    const char*	model;
    float	size;		// model units to map units
    const char*	anim[NUMACTS];
    float	stride;		// map units walked in one turn of the walk
    const char*	hide[3];
    float	r, g, b, glow, rough;
    int		sprite;		// corpses placed as decoration
} look_t;

static const look_t looks[] =
{
    { MT_POSSESSED, "soldado", 3.5, { "stand","walk","land","attack","attack","die","death2","die" }, 62,
	{ "armor+","helmet" }, .60,.70,.52, 1,.9, SPR_POSS },
    { MT_SHOTGUY, "soldado", 3.6, { "stand","walk","land","attack","attack","death2","die","death2" }, 62,
	{ NULL }, .42,.38,.44, 1.5,.85, SPR_SPOS },
    { MT_WOLFSS, "soldado", 3.6, { "stand","walk","land","attack","attack","death2","die","death2" }, 62,
	{ "helmet" }, .55,.65,1, 1,.85, SPR_SSWV },
    { MT_PLAYER, "soldado", 3.6, { "stand","run","land","attack","attack","die","death2","die" }, 90,
	{ NULL }, .65,1,.6, 2,.85, SPR_PLAY },
    { MT_COMPANION, "soldado", 3.6, { "stand","run","land","attack","attack","die","death2","die" }, 90,
	{ NULL }, .5,.72,.95, 2.5,.8, -1 },
    { MT_CHAINGUY, "pesado", 21, { "idle","walk","pain","attack","attack","die","die","die" }, 60,
	{ NULL }, 1,.72,.62, 1,.8, SPR_CPOS },
    { MT_TROOP, "mantis", 21, { "stand","walk","pain","attack","attack2","die","die2","die" }, 60,
	{ NULL }, 1.15,.95,.8, 5,.85, SPR_TROO },
    { MT_SERGEANT, "marauder", 9.5, { "stand","run","pain1","attack","attack","die","die2","die" }, 95,
	{ NULL }, 1.25,.85,.8, 3,.8, SPR_SARG },
    { MT_SHADOWS, "marauder", 9.5, { "stand","run","pain1","attack","attack","die","die2","die" }, 95,
	{ NULL }, .7,.8,1.1, 3,.5, -1 },
    { MT_KNIGHT, "dragoon", 4.4, { "stand","walk","pain","attack","attack2","die","die","die" }, 90,
	{ NULL }, 1.1,1,.85, 5,.8, SPR_BOS2 },
    { MT_BRUISER, "dragoon", 5.0, { "stand","walk","pain","attack","attack2","die","die","die" }, 100,
	{ NULL }, 1.5,.55,.45, 6,.75, SPR_BOSS },
    { MT_BABY, "arana", 66, { "stand","walk","pain1","attack","attack2","die","die2","die" }, 90,
	{ NULL }, .9,1,.7, 6,.7, SPR_BSPI },
    { MT_SPIDER, "arana", 135, { "stand","walk","pain1","attack","attack2","die","die2","die" }, 190,
	{ NULL }, 1.2,.8,.7, 8,.7, SPR_SPID },
    { MT_UNDEAD, "pesado", 23.5, { "idle","run","pain","attack","attack","die","die","die" }, 100,
	{ NULL }, 1.9,1.75,1.5, 2,.6, SPR_SKEL },
    { MT_FATSO, "tyrant", 12.5, { "stand","walk","pain1","attack2","attack","die","die2","die" }, 70,
	{ NULL }, 1.9,1.35,.55, 4,.8, SPR_FATT },
    { MT_VILE, "mantis", 24, { "stand","run","pain","attack","attack2","die","die2","die" }, 120,
	{ NULL }, 2.1,1.9,1.5, 12,.5, SPR_VILE },
    { MT_CYBORG, "tyrant", 22, { "stand","walk","pain1","attack2","attack","die","die2","die" }, 120,
	{ NULL }, 1.1,.9,.85, 2,.7, SPR_CYBR },
};
#define NUMLOOKS ((int)(sizeof(looks)/sizeof(looks[0])))

static struct
{
    int		model, anim[NUMACTS], frames[NUMACTS];
    float	fps[NUMACTS];
    unsigned	hide;
} ready[NUMLOOKS];
static int	loaded;
static void HD_LoadArms (void);
static void HD_LoadItems (void);
static signed char lookof[NUMMOBJTYPES];

typedef struct
{
    void*	mo;
    int		type, seen;
    float	x, y, z, yaw, phase, speed;
    int		act, oldact;
    float	frame, oldframe, blend;
} track_t;
#define NUMTRACKS 4096
static track_t	tracks[NUMTRACKS];
static int	now, moving;
static float	step;

#define MAXACTORS 1024
static hdactor_t actors[MAXACTORS];
static int	numactors;

void HD_ActorsReset (void)
{
    int		i, k;

    memset (tracks, 0, sizeof(tracks));
    numactors = 0;
    if (loaded)
	return;
    loaded = 1;
    HD_LoadArms ();
    HD_LoadItems ();
    memset (lookof, -1, sizeof(lookof));
    for (i=0 ; i<NUMLOOKS ; i++)
    {
	const look_t* l = &looks[i];
	int m = ready[i].model = Mac_Model (l->model);
	if (m < 0)
	    continue;
	for (k=0 ; k<NUMACTS ; k++)
	{
	    ready[i].anim[k] = Mac_ModelAnim (m, l->anim[k], &ready[i].frames[k], &ready[i].fps[k]);
	    if (ready[i].anim[k] < 0)
		break;
	}
	if (k < NUMACTS)
	    continue;
	for (k=0 ; k<3 && l->hide[k] ; k++)
	{
	    int part = Mac_ModelPart (m, l->hide[k]);
	    if (part >= 0) ready[i].hide |= 1u<<part;
	}
	lookof[l->type] = i;
    }
}

int HD_ActorsBegin (float dt)
{
    numactors = 0;
    now++;
    step = dt;
    return 0;
}

const hdactor_t* HD_ActorList (int* n) { *n = numactors; return actors; }

static track_t* HD_Track (void* mo, int* fresh)
{
    unsigned	h = (unsigned)((size_t)mo>>4)*2654435761u>>20, i;
    track_t*	spare = NULL;

    for (i=0 ; i<32 ; i++)
    {
	track_t* t = &tracks[(h+i)&(NUMTRACKS-1)];
	if (t->mo == mo)
	{
	    *fresh = now-t->seen > 20;
	    return t;
	}
	if (!spare && (!t->mo || now-t->seen > 20))
	    spare = t;
	if (!t->mo)
	    break;
    }
    if (spare)
    {
	memset (spare, 0, sizeof(*spare));
	spare->mo = mo;
	*fresh = 1;
    }
    return spare;
}

// Finds the act a state belongs to, and how far into it we are.
static int HD_Act (mobj_t* mo, float* where)
{
    const mobjinfo_t* in = mo->info;
    int		cur = mo->state-states, a, i;
    const int	first[] = { in->seestate, in->spawnstate, in->painstate, in->meleestate,
			    in->missilestate, in->deathstate, in->xdeathstate, in->raisestate };
    static const int act[] = { A_WALK, A_STAND, A_PAIN, A_MELEE, A_MISSILE, A_DIE, A_XDIE, A_RAISE };

    for (a=0 ; a<8 ; a++)
    {
	int s = first[a], total = 0, at = -1;
	for (i=0 ; i<40 && s != S_NULL ; i++)
	{
	    int t = states[s].tics;
	    if (s == cur)
	    {
		float gone = t < 0 ? 1e6f : t-mo->tics+(r_frac < 1 ? r_frac : 1);
		at = 1;
		*where = total+(t < 0 ? 0 : gone < 0 ? 0 : gone > t ? t : gone);
		if (t < 0) { *where = 1; return act[a]; }
	    }
	    if (t < 0)
		break;
	    total += t;
	    s = states[s].nextstate;
	    if (s == first[a] || (a && s == in->seestate))
		break;
	}
	if (at >= 0)
	{
	    *where = total ? *where/total : 0;
	    if (*where > 1) *where = 1;
	    return act[a];
	}
    }
    *where = 0;
    return -1;
}

static int HD_Pickup (mobj_t* mo, float t, float light, const float* cam, const float* fwd);
static hdactor_t* HD_Plain (int model, float r, float g, float b, float glow, float light);
static void HD_Place (float* m, const float* a, const float* l, const float* u, const float* org,
		      float yaw, float pitch, float roll, float size, const float* at, float scale);
static float turn (float a) { return a-6.2831853f*floorf (a/6.2831853f+0.5f); }

int
HD_Actor
( void* m, float t, float light, const float* cam, const float* fwd, const float* right )
{
    mobj_t*		mo = m;
    const look_t*	l;
    hdactor_t*		o;
    track_t*		k;
    int			i, a, fresh = 0;
    float		x, y, z, yaw, e, d, side, ahead, rad, where = 0, dx, dy, n;

    if (!loaded || mo->type >= NUMMOBJTYPES)
	return 0;
    i = lookof[mo->type];
    if (i < 0)
    {
	if (mo->flags & MF_SPECIAL)
	    return HD_Pickup (mo, t, light, cam, fwd);
	// Bodies placed on the map as decoration.
	int f = mo->frame&FF_FRAMEMASK, s;
	if (mo->flags & (MF_SHOOTABLE|MF_SPECIAL|MF_MISSILE|MF_SPAWNCEILING))
	    return 0;
	for (i=0 ; i<NUMLOOKS ; i++)
	    if (looks[i].sprite == (int)mo->sprite && lookof[looks[i].type] == i)
		break;
	if (i == NUMLOOKS)
	    return 0;
	for (s=mobjinfo[looks[i].type].deathstate, a=0 ; a<20 && states[s].tics >= 0 && states[s].nextstate ; a++)
	    s = states[s].nextstate;
	if (f != (states[s].frame&FF_FRAMEMASK))
	    return 0;
	a = A_DIE;
	where = 1;
    }
    else
    {
	if ((int)mo->sprite != looks[i].sprite && looks[i].sprite >= 0)
	    return 0;			// crushed to a puddle
	a = HD_Act (mo, &where);
	if (a < 0)
	    a = mo->health > 0 ? A_STAND : A_DIE, where = 1;
    }
    if (numactors == MAXACTORS)
	return 0;
    l = &looks[i];
    k = HD_Track (mo, &fresh);
    if (!k)
	return 0;

    // DOOM moves them in jerks of a few tics: glide between those.
    x = U(R_Lerp (mo->oldx, mo->x)); y = U(R_Lerp (mo->oldy, mo->y)); z = U(R_Lerp (mo->oldz, mo->z))*ZS;
    yaw = R_LerpAngle (mo->oldangle, mo->angle)*(float)(M_PI/2147483648.0);
    dx = x-k->x; dy = y-k->y;
    if (fresh || k->type != mo->type || dx*dx+dy*dy > 100*100)
    {
	void* id = k->mo;
	memset (k, 0, sizeof(*k));
	k->mo = id; k->type = mo->type;
	k->x = x; k->y = y; k->z = z; k->yaw = yaw;
	k->act = k->oldact = a; k->blend = 1;
	k->phase = ((size_t)mo>>5&255)/255.0f;
	fresh = 1;
    }
    k->seen = now;
    e = 1-expf (-step*13);
    dx = (x-k->x)*e; dy = (y-k->y)*e;
    k->x += dx; k->y += dy;
    k->z += (z-k->z)*(1-expf (-step*20));
    if (mo->health > 0)
	k->yaw += turn (yaw-k->yaw)*(1-expf (-step*9));
    d = sqrtf (dx*dx+dy*dy);
    if (step > 1e-4f)
	k->speed += (d/step-k->speed)*(1-expf (-step*8));
    k->phase += d/l->stride;
    k->phase -= floorf (k->phase);
    if (a == A_WALK && k->speed < 6)
	a = A_STAND;

    if (a != k->act)
    {
	k->oldact = k->act; k->oldframe = k->frame;
	k->act = a;
	k->blend = 0;
    }
    k->blend += step*(a == A_WALK || a == A_STAND ? 5 : 11);
    if (k->blend > 1) k->blend = 1;

    n = ready[i].frames[a]-1;
    if (a == A_WALK)
	k->frame = k->phase*n;
    else if (a == A_STAND)
	k->frame = fmodf (t*ready[i].fps[a]+((size_t)mo>>5&63), n > 0 ? n : 1);
    else if (a == A_RAISE)
	k->frame = (1-where)*n;
    else
	k->frame = where*n;

    // Out of sight only their shadows matter.
    dx = k->x-cam[0]; dy = k->y-cam[1];
    rad = U(mo->info->radius)*2.5f+60;
    ahead = dx*fwd[0]+dy*fwd[1];
    side = fabsf (dx*right[0]+dy*right[1]);
    d = sqrtf (dx*dx+dy*dy);
    o = &actors[numactors];
    o->view = 0;
    o->offscreen = d > rad && (ahead < -rad*0.3f || side > (ahead+rad)*1.35f+rad
	|| mo->subsector->sector->validcount != validcount);
    if (o->offscreen && d > 700)
	return 1;
    numactors++;
    o->model = ready[i].model;
    o->pos[0] = k->x; o->pos[1] = k->y; o->pos[2] = k->z;
    o->yaw = k->yaw;
    o->scale = l->size*ZS;
    o->anim[0] = ready[i].anim[k->oldact]; o->anim[1] = ready[i].anim[k->act];
    o->frame[0] = k->oldframe; o->frame[1] = k->frame;
    o->blend = k->blend*k->blend*(3-2*k->blend);
    o->hide = ready[i].hide;
    o->far = d > 650;
    o->skin.tint.x = l->r; o->skin.tint.y = l->g; o->skin.tint.z = l->b;
    o->skin.tint.w = mo->health > 0 ? l->glow : 0;
    o->skin.light = light;
    o->skin.alpha = mo->flags & MF_SHADOW ? 0.3f : 1;
    o->skin.rough = l->rough;
    o->skin.gun = 0;
    return 1;
}

// ------------------------------------------------------------------- weapons

typedef struct
{
    const char*	model;
    float	size, x, y, z;		// x ahead, y left, z up, from the eye
    float	yaw, pitch, roll;	// degrees
    const char*	hide[2];
    float	kick, rise;		// recoil: back and up
    float	r, g, b, flash;		// muzzle flash
    float	mx, my, mz;		// muzzle, for models without a mark
    float	tr, tg, tb;
    int		sprite;			// the one lying on the floor
    float	cx, cy, cz, floor;	// its middle, and size there
    const char*	bare[2];		// hands to leave out there
} arm_t;

static const arm_t arms[NUMWEAPONS] =
{
    { "a_escopeta", 1, 3, 1.2, 1.5, 0,0,0, { "shotgun", "hand+" }, 0,0, 0,0,0,0, 0,0,0, 1,1,1, -1 },
    { "a_pistola", 1, 0,0,0, 0,0,0, { NULL }, 1.1,7, 1,.7,.35,.8, 15,-3.8,-3, 1,1,1, -1 },
    { "a_escopeta", 1, 0,0,0, 0,0,0, { NULL }, 2.0,8, 1,.7,.35,1.5, 0,0,0, 1,1,1,
	SPR_SHOT, 11.5,-3.8,-5, 2.4, { "hand", "hand+" } },
    { "a_ametralladora", 1.9, 6,-4.2,-6, 0,0,0, { NULL }, .45,.8, 1,.75,.4,1.1, 7,0,0, 1,1,1,
	SPR_MGUN, 1.8,0,0, 3.8, { NULL } },
    { "a_cohetes", .36, 8,-4.6,-7.2, 0,0,0, { NULL }, 2.6,7, 1,.6,.25,1.8, 32,0,5, 1,1,1,
	SPR_LAUN, 5,1,5, .8, { NULL } },
    { "a_plasma", 1, 0,0,0, 90,0,0, { NULL }, .35,.5, .35,.55,1,.9, 0,0,0, 1,1,1,
	SPR_PLAS, -5,-13,-8, 2.1, { "legacy_hand", "legacy_hand+" } },
    { "a_bfg", 1, 0,0,0, 0,0,0, { NULL }, 2.4,8, .3,1,.35,2.2, 0,0,0, .8,1.1,.8,
	SPR_BFUG, 12.5,-3.3,-5.6, 2.6, { "hand", NULL } },
    { "a_motosierra", .34, 5.5,-3.6,-5.8, 0,4,0, { NULL }, .2,.3, 0,0,0,0, 0,0,0, 1,1,1,
	SPR_CSAW, 6,1.7,-1, .75, { NULL } },
    { "a_escopeta", 1, 0,0,0, 0,0,0, { NULL }, 3.2,14, 1,.7,.35,2.3, 0,0,0, 1.0,.72,.55,
	SPR_SGN2, 11.5,-3.8,-5, 2.7, { "hand", "hand+" } },
};
static struct { int model, idle, fire, reload, nidle, nfire, nreload; float fps; unsigned hide, bare; } gun[NUMWEAPONS];
static float	since = 100, spin, spinspeed, lastyaw, lastpitch, swayx, swayy;
static float	flashpos[3], flashrgb[3], flashsize;
#define EYE	0.42f		// drawn small and close: looks the same, never touches walls

static void HD_LoadArms (void)
{
    int		i, k;
    float	f;

    for (i=0 ; i<NUMWEAPONS ; i++)
    {
	int m = gun[i].model = Mac_Model (arms[i].model);
	if (m < 0)
	    continue;
	gun[i].idle = Mac_ModelAnim (m, "idle", &gun[i].nidle, &f);
	gun[i].fire = Mac_ModelAnim (m, "fire", &gun[i].nfire, &gun[i].fps);
	gun[i].reload = Mac_ModelAnim (m, "reload", &gun[i].nreload, &f);
	if (gun[i].idle < 0)
	    gun[i].model = -1;
	for (k=0 ; k<2 ; k++)
	{
	    int p = arms[i].hide[k] ? Mac_ModelPart (m, arms[i].hide[k]) : -1;
	    if (p >= 0) gun[i].hide |= 1u<<p;
	    p = arms[i].bare[k] ? Mac_ModelPart (m, arms[i].bare[k]) : -1;
	    if (p >= 0) gun[i].bare |= 1u<<p;
	}
    }
}

void HD_Fired (void) { since = 0; }

int HD_ViewFlash (float* pos, float* rgb, float* size)
{
    int		i;

    if (flashsize <= 0)
	return 0;
    for (i=0 ; i<3 ; i++) { pos[i] = flashpos[i]; rgb[i] = flashrgb[i]; }
    *size = flashsize;
    return 1;
}

static void HD_Skin (hdactor_t* o, const arm_t* w, float light)
{
    o->skin.tint.x = w->tr; o->skin.tint.y = w->tg; o->skin.tint.z = w->tb; o->skin.tint.w = 3;
    o->skin.light = light;
    o->skin.alpha = 1;
    o->skin.rough = 0.75f;
}

// rows = base(ahead, left, up) * turn * size
static void HD_Place (float* m, const float* a, const float* l, const float* u, const float* org,
		      float yaw, float pitch, float roll, float size, const float* at, float scale)
{
    float	sy = sinf (yaw), cy = cosf (yaw), sp = sinf (pitch), cp = cosf (pitch), sr = sinf (roll), cr = cosf (roll);
    float	r[9] = { cy*cp, -sy*cr-cy*sp*sr, sy*sr-cy*sp*cr,
			 sy*cp, cy*cr-sy*sp*sr, -cy*sr-sy*sp*cr,
			 sp, cp*sr, cp*cr };
    int		i, k;

    for (i=0 ; i<3 ; i++)
    {
	for (k=0 ; k<3 ; k++)
	    m[i*4+k] = (a[i]*r[k]+l[i]*r[3+k]+u[i]*r[6+k])*size*scale;
	m[i*4+3] = org[i]+(a[i]*at[0]+l[i]*at[1]+u[i]*at[2])*scale;
    }
}

int
HD_ViewWeapon
( void* player, const float* cam, const float* fwd, const float* right, const float* up, float light )
{
    extern fixed_t	oldpsprites[NUMPSPRITES][2];
    player_t*		pl = player;
    pspdef_t*		ps = &pl->psprites[ps_weapon];
    int			w = pl->readyweapon, i, s, n, attack = 0, total = 0, at = 0;
    const arm_t*	a;
    hdactor_t*		o;
    float		sx, sy, low, kick, yaw, pitch, dyaw, d, pos[3], left[3], where = 0, tip[3], cyc;
    const float		deg = M_PI/180;

    flashsize = 0;
    if (!ps->state)
	return 1;
    if (w < 0 || w >= NUMWEAPONS || gun[w].model < 0 || numactors == MAXACTORS)
	return 0;
    a = &arms[w];

    s = weaponinfo[w].atkstate;
    for (i=0 ; i<24 && s != S_NULL && s != weaponinfo[w].readystate ; i++)
    {
	if (&states[s] == ps->state)
	{
	    attack = 1;
	    at = total+states[s].tics-ps->tics;
	}
	total += states[s].tics;
	s = states[s].nextstate;
	if (s == weaponinfo[w].atkstate)
	    break;
    }
    if (attack && total)
	where = (at+(r_frac < 1 ? r_frac : 1))/total;
    since += step;

    sx = U(R_Lerp (oldpsprites[ps_weapon][0], ps->sx));
    sy = U(R_Lerp (oldpsprites[ps_weapon][1], ps->sy))-32;
    low = sy > 16 ? (sy-16)/80 : 0;
    if (sy > 16) sy = 16;
    if (low > 1) low = 1;

    // Heavy things lag behind the view.
    yaw = atan2f (fwd[1], fwd[0]);
    pitch = asinf (fwd[2] < -1 ? -1 : fwd[2] > 1 ? 1 : fwd[2]);
    dyaw = turn (yaw-lastyaw);
    d = 1-expf (-step*10);
    if (fabsf (dyaw) < 1 && step > 0)
    {
	swayx += dyaw; swayy += pitch-lastpitch;
    }
    swayx -= swayx*d; swayy -= swayy*d;
    if (swayx > .12f) swayx = .12f;
    if (swayx < -.12f) swayx = -.12f;
    if (swayy > .1f) swayy = .1f;
    if (swayy < -.1f) swayy = -.1f;
    lastyaw = yaw; lastpitch = pitch;

    kick = since < 0.03f ? since/0.03f : expf (-(since-0.03f)*(w == wp_supershotgun || w == wp_missile || w == wp_bfg ? 7 : 12));
    pos[0] = a->x-kick*a->kick;
    pos[1] = a->y-sx*0.05f;
    pos[2] = a->z-sy*0.05f-low*13;
    pitch = a->pitch*deg+kick*a->rise*deg-low*0.5f-swayy;
    yaw = a->yaw*deg-swayx;

    o = &actors[numactors++];
    memset (o, 0, sizeof(*o));
    o->model = gun[w].model;
    o->hide = gun[w].hide;
    o->view = 1;
    o->anim[0] = o->anim[1] = gun[w].idle;
    o->blend = 1;
    n = gun[w].nidle;
    if (n > 1)
	o->frame[1] = fmodf (leveltime/(float)TICRATE*12+r_frac*12/TICRATE, n-1);
    if (w == wp_chaingun || w == wp_chainsaw)
    {
	// Runs up while firing, and down again.
	float want = w == wp_chaingun ? since < 0.25f : attack ? 1 : 0.12f;
	spinspeed += (want-spinspeed)*(1-expf (-step*(want > spinspeed ? 14 : 3)));
	spin += step*spinspeed*(w == wp_chaingun ? 40 : 60);
	if (gun[w].fire >= 0 && gun[w].nfire > 1)
	{
	    spin = fmodf (spin, gun[w].nfire-1);
	    o->anim[0] = o->anim[1] = gun[w].fire;
	    o->frame[1] = spin;
	}
	if (w == wp_chainsaw)
	{
	    cyc = leveltime+r_frac;
	    pos[1] += sinf (cyc*2.9f)*(attack ? .10f : .03f);
	    pos[2] += cosf (cyc*3.7f)*(attack ? .12f : .03f);
	    if (attack) pos[0] += 1.6f;
	}
    }
    else if (w == wp_fist)
    {
	if (attack)
	{
	    float p = where < .35f ? where/.35f : 1-(where-.35f)/.65f;
	    p = p*p*(3-2*p);
	    pos[0] += p*7; pos[1] += p*3.4f; pos[2] += p*2.2f;
	}
    }
    else if (gun[w].fire >= 0)
    {
	float f = since*gun[w].fps, end = gun[w].nfire-1, late;
	if (w == wp_supershotgun && gun[w].reload >= 0 && attack && since > .32f)
	{
	    // Loads both barrels in the time the game takes for it.
	    late = (since-.32f)/(total/(float)TICRATE-.42f);
	    o->anim[0] = gun[w].fire; o->frame[0] = f < end ? f : end;
	    o->anim[1] = gun[w].reload;
	    o->frame[1] = (late > 1 ? 1 : late)*(gun[w].nreload-1);
	    o->blend = (since-.32f)*8;
	}
	else if (f < end)
	{
	    o->anim[0] = o->anim[1] = gun[w].fire;
	    o->frame[0] = o->frame[1] = f;
	}
	else if (f < end+4)
	{
	    o->anim[0] = gun[w].fire; o->frame[0] = end;
	    o->blend = (f-end)/4;
	}
	if (o->blend > 1) o->blend = 1;
    }

    for (i=0 ; i<3 ; i++) left[i] = -right[i];
    HD_Place (o->m, fwd, left, up, cam, yaw, pitch, a->roll*deg, a->size, pos, EYE);
    HD_Skin (o, a, light);
    if (pl->powers[pw_invisibility] > 4*32 || pl->powers[pw_invisibility] & 8)
	o->skin.alpha = 0.35f;

    if (a->flash > 0 && since < 0.085f)
    {
	if (!Mac_ModelFlash (o->model, o->anim[1], o->frame[1], tip))
	    { tip[0] = a->mx; tip[1] = a->my; tip[2] = a->mz; }
	for (i=0 ; i<3 ; i++)
	    flashpos[i] = o->m[i*4]*tip[0]+o->m[i*4+1]*tip[1]+o->m[i*4+2]*tip[2]+o->m[i*4+3];
	flashrgb[0] = a->r; flashrgb[1] = a->g; flashrgb[2] = a->b;
	flashsize = a->flash*(1-since/0.14f);
    }
    return 1;
}

// A weapon waiting to be picked up turns slowly above the floor.
static int HD_Pickup (mobj_t* mo, float t, float light, const float* cam, const float* fwd)
{
    static const float	up[3] = { 0, 0, 1 };
    float		a[3], l[3], at[3], org[3], c, s, r = t*1.1f+((size_t)mo>>5&63), dx, dy;
    const arm_t*	w;
    hdactor_t*		o;
    int			i;

    for (i=0 ; i<NUMWEAPONS ; i++)
	if (arms[i].sprite == (int)mo->sprite && arms[i].floor > 0 && gun[i].model >= 0)
	    break;
    if (i == NUMWEAPONS)
	return HD_Static (mo->sprite, mo, 0, light, cam, fwd);
    if (numactors == MAXACTORS)
	return 0;
    dx = U(mo->x)-cam[0]; dy = U(mo->y)-cam[1];
    if (dx*fwd[0]+dy*fwd[1] < -60 || dx*dx+dy*dy > 2500*2500)
	return 1;
    w = &arms[i];
    o = &actors[numactors++];
    memset (o, 0, sizeof(*o));
    o->model = gun[i].model;
    o->hide = gun[i].hide|gun[i].bare;
    o->view = 2;
    o->anim[0] = o->anim[1] = gun[i].idle;
    o->blend = 1;
    o->far = dx*dx+dy*dy > 500*500;
    c = cosf (r); s = sinf (r);
    a[0] = c; a[1] = s; a[2] = 0; l[0] = -s; l[1] = c; l[2] = 0;
    at[0] = -w->cx*w->floor; at[1] = -w->cy*w->floor; at[2] = -w->cz*w->floor;
    org[0] = U(mo->x); org[1] = U(mo->y); org[2] = U(R_Lerp (mo->oldz, mo->z))*ZS+17+sinf (t*2+r)*1.5f;
    HD_Place (o->m, a, l, up, org, 0, 0, 0, w->floor, at, 1);
    HD_Skin (o, w, light < .35f ? .35f : light);
    return 1;
}

// ------------------------------------------------- things made of plain shapes

static const struct { int sprite; const char* model; float size, glow; int floats; } items[] =
{
    { SPR_CLIP, "o_cargador", 1, 2 }, { SPR_AMMO, "o_balas", 1, 2 }, { SPR_SHEL, "o_cartuchos", 1.1, 2 },
    { SPR_SBOX, "o_cajacartuchos", 1, 2 }, { SPR_ROCK, "o_cohete", 1, 2 }, { SPR_BROK, "o_cajacohetes", 1, 2 },
    { SPR_CELL, "o_celda", 1, 4 }, { SPR_CELP, "o_bateria", 1, 4 }, { SPR_BPAK, "o_mochila", 1, 2 },
    { SPR_STIM, "o_estimulante", 1, 2 }, { SPR_MEDI, "o_botiquin", 1, 2 },
    { SPR_BON1, "o_frasco", 1, 2 }, { SPR_BON2, "o_casco", 1, 2.5 },
    { SPR_ARM1, "o_chaleco", 1, 4, 1 }, { SPR_ARM2, "o_megachaleco", 1, 4, 1 },
    { SPR_SOUL, "o_alma", 1, 5, 1 }, { SPR_MEGA, "o_mega", 1.1, 5, 1 },
    { SPR_PINV, "o_invulnerable", 1, 5, 1 }, { SPR_PINS, "o_invisible", 1, 5, 1 },
    { SPR_PSTR, "o_berserker", 1, 4 }, { SPR_SUIT, "o_traje", 1.25, 3 },
    { SPR_PMAP, "o_mapa", 1, 3, 1 }, { SPR_PVIS, "o_visor", 1, 4, 1 },
    { SPR_BKEY, "o_tarjeta_blue", 1, 5, 1 }, { SPR_YKEY, "o_tarjeta_yellow", 1, 5, 1 }, { SPR_RKEY, "o_tarjeta_red", 1, 5, 1 },
    { SPR_BSKU, "o_calavera_blue", 1, 6, 1 }, { SPR_YSKU, "o_calavera_yellow", 1, 6, 1 }, { SPR_RSKU, "o_calavera_red", 1, 6, 1 },
    { SPR_BAR1, "o_barril", 1, 3 }, { SPR_FCAN, "o_barrilfuego", 1, 5 },
    { SPR_TRE1, "o_tronco", 1, 0 }, { SPR_TRE2, "o_arbolseco0", 1, 0 }, { SPR_SMIT, "o_arbol0", 1, 0 },
    { SPR_TRED, "o_antorcha", 1, 5 }, { SPR_TGRN, "o_antorcha", 1, 0 }, { SPR_TBLU, "o_antorcha", 1, 0 },
    { SPR_SMRT, "o_antorcha_b", 1, 5 }, { SPR_SMGT, "o_antorcha_b", 1, 0 }, { SPR_SMBT, "o_antorcha_b", 1, 0 },
    { SPR_TLMP, "o_lampara", 1, 6 }, { SPR_TLP2, "o_lampara_b", 1, 6 }, { SPR_COLU, "o_columnaluz", 1, 5 },
    { SPR_CAND, "o_vela", 1, 0 }, { SPR_CBRA, "o_candelabro", 1, 0 },
    { SPR_COL1, "o_columna1", 1, 0 }, { SPR_COL2, "o_columna2", 1, 0 }, { SPR_COL3, "o_columna3", 1, 0 }, { SPR_COL4, "o_columna4", 1, 0 },
    { SPR_COL5, "o_columna5", 1, 1 }, { SPR_COL6, "o_columna6", 1, 4 }, { SPR_ELEC, "o_pilar", 1, 3 },
    { SPR_CEYE, "o_ojo", 1, 4, 1 }, { SPR_FSKU, "o_craneos", 1, 5 },
    { -1, "o_arbolseco1", 1, 0 }, { -1, "o_arbolseco2", 1, 0 }, { -1, "o_arbol1", 1, 0 }, { -1, "o_arbol2", 1, 0 },
};
#define NUMITEMS ((int)(sizeof(items)/sizeof(items[0])))
static short	itemmodel[NUMITEMS], shotmodel, floater[5];
static short	itemof[NUMSPRITES];

static void HD_LoadItems (void)
{
    int		i;

    memset (itemof, -1, sizeof(itemof));
    for (i=0 ; i<NUMITEMS ; i++)
    {
	itemmodel[i] = Mac_Model (items[i].model);
	if (items[i].sprite >= 0) itemof[items[i].sprite] = i;
    }
    floater[0] = Mac_Model ("o_alma_perdida");
    floater[1] = Mac_Model ("o_caco"); floater[2] = Mac_Model ("o_caco_b");
    floater[3] = Mac_Model ("o_dolor"); floater[4] = Mac_Model ("o_dolor_b");
    shotmodel = Mac_Model ("o_proyectil");
}

static hdactor_t* HD_Plain (int model, float r, float g, float b, float glow, float light)
{
    hdactor_t* o = &actors[numactors++];

    memset (o, 0, sizeof(*o));
    o->model = model;
    o->view = 2;
    o->blend = 1;
    o->skin.tint.x = r; o->skin.tint.y = g; o->skin.tint.z = b; o->skin.tint.w = glow;
    o->skin.light = light;
    o->skin.alpha = 1;
    o->skin.rough = .7f;
    return o;
}

// hot: 0-1, about to burst
int HD_Static (int sprite, void* m, float hot, float light, const float* cam, const float* fwd)
{
    static const float	up[3] = { 0, 0, 1 }, none[3] = { 0, 0, 0 };
    mobj_t*		mo = m;
    float		a[3], l[3], org[3], c, s, dx, dy, r = ((size_t)mo>>5&63)*.0982f, t = (leveltime+r_frac)/(float)TICRATE;
    hdactor_t*		o;
    int			i;

    i = sprite >= 0 && sprite < NUMSPRITES ? itemof[sprite] : -1;
    if (i < 0 || itemmodel[i] < 0 || numactors == MAXACTORS)
	return 0;
    // No two trees alike.
    if (sprite == SPR_TRE2 || sprite == SPR_SMIT)
    {
	int k = ((size_t)mo>>6)%3;
	if (k) i = NUMITEMS-5+(sprite == SPR_SMIT ? 2 : 0)+k;
    }
    dx = U(mo->x)-cam[0]; dy = U(mo->y)-cam[1];
    if (dx*fwd[0]+dy*fwd[1] < -60 || dx*dx+dy*dy > 3000*3000
	|| (dx*dx+dy*dy > 400*400 && mo->subsector->sector->validcount != validcount))
	return 1;
    org[0] = U(R_Lerp (mo->oldx, mo->x)); org[1] = U(R_Lerp (mo->oldy, mo->y));
    org[2] = U(R_Lerp (mo->oldz, mo->z))*ZS;
    if (items[i].floats)
    {
	org[2] += 6+sinf (t*2.2f+r)*1.6f;
	r += t*1.3f;
    }
    if (hot > 0)
    {
	org[0] += sinf (t*90)*hot; org[1] += cosf (t*77)*hot;
    }
    c = cosf (r); s = sinf (r);
    a[0] = c; a[1] = s; a[2] = 0; l[0] = -s; l[1] = c; l[2] = 0;
    o = HD_Plain (itemmodel[i], 1+hot*5, 1+hot*1.2f, 1, items[i].glow+hot*6, light);
    if (items[i].floats && light < .4f)
	o->skin.light = .4f;
    HD_Place (o->m, a, l, up, org, 0, 0, 0, items[i].size, none, 1);
    return 1;
}

// The nose is at the top of the model.
void HD_RocketModel (const float* pos, const float* d, float size, float roll, float light, int far)
{
    static const float	none[3] = { 0, 0, 0 };
    float		a[3], l[3], org[3], n;
    hdactor_t*		o;
    int			i;

    if (shotmodel < 0 || numactors == MAXACTORS)
	return;
    a[0] = -d[1]; a[1] = d[0]; a[2] = 0;
    n = sqrtf (a[0]*a[0]+a[1]*a[1]);
    if (n < 1e-3f) { a[0] = 1; a[1] = 0; n = 1; }
    a[0] /= n; a[1] /= n;
    l[0] = d[1]*a[2]-d[2]*a[1]; l[1] = d[2]*a[0]-d[0]*a[2]; l[2] = d[0]*a[1]-d[1]*a[0];
    for (i=0 ; i<3 ; i++) org[i] = pos[i]-d[i]*9*size;
    o = HD_Plain (shotmodel, 1, 1, 1, 3, light);
    HD_Place (o->m, a, l, d, org, roll, 0, 0, size, none, 1);
    o->far = far;
}

float HD_Progress (void* m, int start, int* inside)
{
    mobj_t*	mo = m;
    int		s = start, i, total = 0;
    float	at = -1;

    for (i=0 ; i<30 && s != S_NULL ; i++)
    {
	int t = states[s].tics;
	if (&states[s] == mo->state)
	    at = total+(t < 0 ? 0 : t-mo->tics+(r_frac < 1 ? r_frac : 1));
	if (t < 0)
	    break;
	total += t;
	s = states[s].nextstate;
	if (s == start)
	    break;
    }
    *inside = at >= 0;
    return at < 0 || !total ? 0 : at > total ? 1 : at/total;
}

// The ones that fly: no legs to move, but they breathe, lean and gape.
int HD_Floater (void* m, float t, float light, const float* cam, const float* fwd)
{
    static const float	up[3] = { 0, 0, 1 };
    mobj_t*		mo = m;
    int			kind = mo->type == MT_SKULL ? 0 : mo->type == MT_HEAD ? 1 : mo->type == MT_PAIN ? 3 : -1, act, fresh = 0, open = 0, i;
    track_t*		k;
    hdactor_t*		o;
    float		x, y, z, yaw, e, where = 0, pitch = 0, roll = 0, sq = 1, a[3], l[3], u[3], org[3], at[3] = { 0, 0, 0 }, dx, dy, bob, h;

    if (kind < 0 || floater[kind] < 0 || numactors == MAXACTORS)
	return 0;
    act = HD_Act (mo, &where);
    if (act == A_DIE && kind != 1)
	return 1;			// burst: only the blast is left
    k = HD_Track (mo, &fresh);
    if (!k)
	return 0;
    x = U(R_Lerp (mo->oldx, mo->x)); y = U(R_Lerp (mo->oldy, mo->y)); z = U(R_Lerp (mo->oldz, mo->z))*ZS;
    yaw = R_LerpAngle (mo->oldangle, mo->angle)*(float)(M_PI/2147483648.0);
    dx = x-k->x; dy = y-k->y;
    if (fresh || k->type != mo->type || dx*dx+dy*dy > 120*120)
    {
	void* id = k->mo;
	memset (k, 0, sizeof(*k));
	k->mo = id; k->type = mo->type;
	k->x = x; k->y = y; k->z = z; k->yaw = yaw;
    }
    k->seen = now;
    e = 1-expf (-step*(kind ? 11 : 24));
    dx = (x-k->x)*e; dy = (y-k->y)*e;
    k->x += dx; k->y += dy; k->z += (z-k->z)*e;
    if (mo->health > 0)
	k->yaw += turn (yaw-k->yaw)*(1-expf (-step*9));
    if (step > 1e-4f)
	k->speed += (sqrtf (dx*dx+dy*dy)/step-k->speed)*(1-expf (-step*6));

    dx = k->x-cam[0]; dy = k->y-cam[1];
    if (dx*fwd[0]+dy*fwd[1] < -90 || (dx*dx+dy*dy > 500*500 && mo->subsector->sector->validcount != validcount))
	return 1;

    h = ((size_t)mo>>5&63);
    bob = mo->health > 0 ? sinf (t*2.1f+h)*(kind ? 3.2f : 1.6f) : 0;
    pitch = -(k->speed > 200 ? 200 : k->speed)*.0011f;
    if (act == A_PAIN) { roll = sinf (where*9)*.28f; pitch += .3f*(1-where); open = 1; }
    if (act == A_MISSILE || act == A_MELEE) { open = where > .25f; pitch += sinf (where*3.1416f)*.22f; }
    if (act == A_DIE || mo->health <= 0)
    {
	// Rolls over and goes flat.
	open = 1;
	roll = where*1.15f; pitch = .3f*where;
	sq = 1-.5f*where*where;
    }
    l[0] = -cosf (k->yaw); l[1] = -sinf (k->yaw); l[2] = 0;	// models look the other way
    a[0] = l[1]; a[1] = -l[0]; a[2] = 0;
    for (i=0 ; i<3 ; i++) u[i] = up[i]*sq;
    org[0] = k->x; org[1] = k->y; org[2] = k->z+(kind ? 4 : 10)+bob;
    o = HD_Plain (floater[kind+(kind && open)], 1, 1, 1, act == A_MISSILE ? 7 : mo->health > 0 ? 3.5f : 0, light);
    HD_Place (o->m, a, l, u, org, 0, roll, pitch, 1+(kind && mo->health > 0 ? sinf (t*3+h)*.012f : 0), at, 1);
    o->far = dx*dx+dy*dy > 700*700;
    return 1;
}
