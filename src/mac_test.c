// Headless driver for automated tests: a random player, no window, no audio.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include "doomdef.h"
#include "doomstat.h"
#include "info.h"
#include "voz.h"
#include "p_local.h"
#include "r_state.h"
#include "g_game.h"
#include "mac_host.h"

extern boolean	singletics;
static int	frames, maxframes, shot, savetest, pending;
static unsigned	seed = 1;
static macevent_t q[8];
static int	qn;
static int	sx, sy, stime, shealth;

static int rnd (int n) { seed = seed*1103515245u + 12345u; return (seed>>16) % n; }

void Mac_VideoInit (int f)
{
    char* e;
    singletics = true;
    maxframes = (e = getenv ("T_FRAMES")) ? atoi (e) : 350;
    shot = (e = getenv ("T_SHOT")) ? atoi (e) : 0;
    savetest = getenv ("T_SAVE") != NULL;
}
void Mac_VideoShutdown (void) { }
void Mac_CaptureMouse (int on) { }

void Mac_ScreenSize (int* w, int* h) { *w = 2560; *h = 1600; }
int Mac_WritePNG (const char* n, const unsigned* p, int w, int h) { return 0; }

static double now (void)
{
    struct timespec t;
    clock_gettime (CLOCK_MONOTONIC, &t);
    return t.tv_sec*1e3 + t.tv_nsec/1e6;
}
static double last;
static float times[100000];
void P_ExplodeMissile (mobj_t* mo);
static char heard[200];
static int ntimes;
static double gpusum, gpumax;
static int cmpf (const void* a, const void* b) { return *(float*)a > *(float*)b ? 1 : -1; }

void Mac_Present (const unsigned* p, int w, int h, const float* mul, const float* add, const unsigned char* gamma)
{
    static const int keys[] = { 'w','w','w','s','a','d',0xac,0xae,'e',0x80+0x1d,0x80+0x1d,'2','3','4','5' };
    static int held[15];
    int i;

    double cpu = last ? now ()-last : 0;
#ifdef HDBENCH
    extern double Bench_Present (const unsigned*, int, int, const float*, const float*, const unsigned char*, unsigned*, int, int);
    static unsigned* rb;
    static float one[3] = {1,1,1}, zero[3];
    int OW = getenv ("T_W") ? atoi (getenv ("T_W")) : 2560, OH = getenv ("T_H") ? atoi (getenv ("T_H")) : 1600;
    double gpu;
    { extern float hd_pitch; if (getenv ("T_PITCH")) hd_pitch = atof (getenv ("T_PITCH")); }
    if (!rb) rb = malloc (OW*OH*4);
    gpu = Bench_Present (p, w, h, mul, add, gamma, shot && frames+1 == shot ? rb : NULL, OW, OH);
    p = rb; w = OW; h = OH; mul = one; add = zero;
    { static unsigned char id[256]; int k; for (k=0 ; k<256 ; k++) id[k] = k; gamma = id; }
    if (gamestate == GS_LEVEL && ntimes < 100000) { gpusum += gpu; if (gpu > gpumax && ntimes > 5) gpumax = gpu; times[ntimes++] = getenv ("T_CPU") ? cpu : gpu; }
#else
    if (last && gamestate == GS_LEVEL && ntimes < 100000) times[ntimes++] = cpu;
#endif
    frames++;
    if (shot && frames == shot)
    {
	FILE* f = fopen (getenv ("T_OUT"), "wb");
	fprintf (f, "P6 %d %d 255\n", w, h);
	for (i=0 ; i<w*h ; i++)
	{
	    int c, v;
	    for (c=0 ; c<3 ; c++)
	    {
		v = ((p[i]>>(16-c*8))&255)*mul[c] + add[c]*255 + 0.5;
		fputc (gamma[v < 0 ? 0 : v > 255 ? 255 : v], f);
	    }
	}
	fclose (f);
    }
    if (getenv ("T_BOT") && gamestate == GS_LEVEL && !menuactive)
    {
	players[0].cheats |= CF_GODMODE;
	if (frames == 5)
	    for (i=0 ; i<NUMWEAPONS ; i++) players[0].weaponowned[i] = true;
	if (frames % 100 == 5)
	    for (i=0 ; i<NUMAMMO ; i++) players[0].ammo[i] = 100;
	i = rnd (15);
	held[i] ^= 1;
	q[0] = (macevent_t){ held[i] ? MAC_KEYDOWN : MAC_KEYUP, keys[i], 0, 0, 0 };
	qn = 1;
    }
    if (getenv ("T_SAY") && frames == atoi (getenv ("T_SAY"))) strcpy (heard, strchr (getenv ("T_SAY"), ':')+1);
    if (getenv ("T_NAV") && gamestate == GS_LEVEL && frames > 40)
    {
	// Follows her wherever she leads, unhurt, and reports where it ends.
	static double best = 1e9; static int kind = 9; int k; mobj_t *v = NULL, *p = players[0].mo; thinker_t* th;
	players[0].cheats |= CF_GODMODE;
	for (th=thinkercap.next ; th!=&thinkercap ; th=th->next) if (th->function.acp1 == (actionf_p1)P_MobjThinker && ((mobj_t *)th)->type == MT_COMPANION) v = (mobj_t *)th;
	if (frames == 41) strcpy (heard, "llévame a la salida");
	if (v && hypot (v->x-p->x, v->y-p->y)/65536 > 120) { P_TeleportMove (p, v->x, v->y); p->z = p->floorz; }
	if (frames > 60 && kind == 9) { k = Nav_Run (0); if (k) { kind = k; printf ("NAV %d largo %d\n", k, Nav_Length ()); } }
	for (k=0 ; k<numlines && v ; k++) if (lines[k].special == 11 || lines[k].special == 52 || lines[k].special == 197)
	{
	    double x = (lines[k].v1->x/2+lines[k].v2->x/2-v->x)/65536.0, y = (lines[k].v1->y/2+lines[k].v2->y/2-v->y)/65536.0;
	    if (hypot (x, y) < best) best = hypot (x, y);
	}
	if (frames == maxframes-1 || gamestate != GS_LEVEL || (best < 60 && !(frames%500))) printf ("NAVFIN %d cerca %d\n", kind, (int)best);
    }
    if (getenv ("T_WHERE") && gamestate == GS_LEVEL && frames%35 == 0)
    {
	thinker_t* th; for (th=thinkercap.next ; th!=&thinkercap ; th=th->next) { mobj_t* m = (mobj_t *)th; if (th->function.acp1 == (actionf_p1)P_MobjThinker && m->type == MT_COMPANION)
	    printf ("COMP t%d d%d hp%d kills%d\n", leveltime, (int)(hypot (m->x-players[0].mo->x, m->y-players[0].mo->y)/65536), m->health, players[0].killcount); }
    }
    if (getenv ("T_GUN") && gamestate == GS_LEVEL)
    {
	int w = atoi (getenv ("T_GUN"));
	if (frames == 4) { for (i=0 ; i<NUMWEAPONS ; i++) players[0].weaponowned[i] = true; for (i=0 ; i<NUMAMMO ; i++) players[0].ammo[i] = 100; players[0].pendingweapon = w; players[0].cheats |= CF_GODMODE; }
	if (getenv ("T_FIRE") && frames == atoi (getenv ("T_FIRE"))) { q[0] = (macevent_t){ MAC_KEYDOWN, KEY_RCTRL, 0, 0, 0 }; qn = 1; }
    }
    if (getenv ("T_SHOTS") && gamestate == GS_LEVEL && frames == atoi (getenv ("T_FIRE")))
    {
	char* s = strdup (getenv ("T_SHOTS")); int k = 0; mobj_t* me = players[0].mo;
	double an = me->angle*(M_PI/2147483648.0);
	for (s=strtok (s, ",") ; s ; s=strtok (NULL, ","), k++)
	{
	    double f = 105, o = (k%4-1.5)*46;
	    mobj_t* m = P_SpawnMobj (me->x+(cos (an)*f+sin (an)*o)*65536, me->y+(sin (an)*f-cos (an)*o)*65536, me->z+(28+k/4*30)*65536, atoi (s));
	    m->target = me; m->momx = sin (an)*3*65536; m->momy = -cos (an)*3*65536;
	    if (getenv ("T_BOOM")) P_ExplodeMissile (m);
	}
    }
    // T_LINE: types to stand in a row, T_ACT: 0 stand 1 walk 2 pain 3 melee 4 missile 5 death, T_HOLD: tics to freeze at
    if (getenv ("T_LINE") && gamestate == GS_LEVEL && frames >= 10)
    {
	static mobj_t* row[16]; static int num; int act = getenv ("T_ACT") ? atoi (getenv ("T_ACT")) : 0;
	mobj_t* me = players[0].mo;
	double an = me->angle*(M_PI/2147483648.0), dist = getenv ("T_DIST") ? atof (getenv ("T_DIST")) : 190, gap = getenv ("T_GAP") ? atof (getenv ("T_GAP")) : 75;
	if (frames == 10)
	{
	    char* s = strdup (getenv ("T_LINE")); int all[16];
	    for (s=strtok (s, ",") ; s ; s=strtok (NULL, ",")) all[num++] = atoi (s);
	    for (i=0 ; i<num ; i++)
	    {
		double o = (i-(num-1)/2.0)*gap;
		mobj_t* m = row[i] = P_SpawnMobj (me->x+(cos (an)*dist+sin (an)*o)*65536, me->y+(sin (an)*dist-cos (an)*o)*65536, ONFLOORZ, all[i]);
		m->angle = me->angle+0x80000000u+(getenv ("T_TURN") ? (angle_t)(atof (getenv ("T_TURN"))*11930464.0) : 0);
	    }
	}
	if (!getenv ("T_GUN")) for (i=0 ; i<NUMPSPRITES ; i++) players[0].psprites[i].state = NULL;
	for (i=0 ; i<num ; i++) row[i]->angle = me->angle+0x80000000u+(getenv ("T_TURN") ? (angle_t)(long long)(atof (getenv ("T_TURN"))*11930464.0) : 0);
	if (frames == 12)
	    for (i=0 ; i<num ; i++)
	    {
		const mobjinfo_t* in = row[i]->info;
		int st[6] = { in->spawnstate, in->seestate, in->painstate, in->meleestate ? in->meleestate : in->missilestate, in->missilestate ? in->missilestate : in->meleestate, in->deathstate };
		row[i]->target = me;
		if (act == 5) row[i]->health = 0;
		P_SetMobjState (row[i], st[act]);
	    }
	if (frames == 12+(getenv ("T_HOLD") ? atoi (getenv ("T_HOLD")) : 1000))
	    for (i=0 ; i<num ; i++) row[i]->tics = -1;
    }
    if (getenv ("T_KEY") && frames == 60)
    {
	q[0] = (macevent_t){ MAC_KEYDOWN, atoi (getenv ("T_KEY")), 0, 0, 0 };
	qn = 1;
    }
    if (getenv ("T_EXIT") && frames == 60)
	G_ExitLevel ();
    if (getenv ("T_POWER") && frames == 60)
	players[0].powers[atoi (getenv ("T_POWER"))] = 1000;
    if (savetest && gamestate == GS_LEVEL)
    {
	if (frames == 300) G_SaveGame (0, "prueba");
	if (frames == 305)
	{
	    sx = players[0].mo->x; sy = players[0].mo->y;
	}
	if (frames == 500) { G_LoadGame ("doomsav0.dsg"); pending = 1; }
	if (pending && frames == 502)
	    printf ("SAVETEST leveltime=%d kills=%d health=%d near=%d\n", leveltime,
		    players[0].killcount, players[0].health,
		    abs (players[0].mo->x-sx) < 100*FRACUNIT && abs (players[0].mo->y-sy) < 100*FRACUNIT);
    }
    if (frames >= maxframes)
    {
	if (ntimes)
	{
	    double sum = 0;
	    qsort (times, ntimes, sizeof(float), cmpf);
	    for (i=0 ; i<ntimes ; i++) sum += times[i];
	    printf ("FRAMEMS %dx%d mean %.2f p50 %.2f p95 %.2f p99 %.2f max %.2f\n", w, h, sum/ntimes,
		    times[ntimes/2], times[ntimes*95/100],
		    times[ntimes*99/100], times[ntimes-1]);
	}
	printf ("TESTOK frames=%d state=%d leveltime=%d\n", frames, gamestate, leveltime);
	exit (0);
    }
    last = now ();
}
int Mac_NextEvent (macevent_t* ev) { if (!qn) return 0; *ev = q[--qn]; return 1; }

#ifndef HDBENCH
#include "hd.h"
// Exercises the scene builder; the test build has no GPU renderer.
int Mac_HasHD (void) { return getenv ("T_HD") != NULL; }
void Mac_HDScene (const hdscene_t* s)
{
    static int most, lights;
    int i;
    for (i=0 ; i<s->nindex ; i++) if (s->index[i] >= s->nverts) { printf ("Error: bad index\n"); exit (1); }
    for (i=0 ; i<s->nactors ; i++)
    {
	const hdactor_t* a = &s->actors[i];
	int e;
	for (e=0 ; e<12 && a->view ; e++) if (!isfinite (a->m[e])) { printf ("Error: bad weapon\n"); exit (1); }
	if (!isfinite (a->pos[0]+a->pos[1]+a->pos[2]+a->yaw+a->frame[0]+a->frame[1]+a->blend)
	    || a->frame[0] < -0.01 || a->frame[0] > 29.01 || a->frame[1] < -0.01 || a->frame[1] > 29.01)
	{ printf ("Error: bad actor\n"); exit (1); }
    }
    for (i=0 ; i<s->nverts*14 ; i++) if (!isfinite (((float *)s->verts)[i])) { printf ("Error: bad vertex\n"); exit (1); }
    if (s->nindex > most || s->nlights > lights)
    { if (s->nindex > most) most = s->nindex; if (s->nlights > lights) lights = s->nlights;
      if (frames > maxframes-300) printf ("HDSCENE tris %d lights %d\n", most/3, lights); }
}
int Mac_Model (const char* n) { return 0; }
int Mac_ModelAnim (int m, const char* n, int* f, float* r) { *f = 30; *r = 30; return 0; }
int Mac_ModelPart (int m, const char* n) { return 1; }
int Mac_ModelFlash (int m, int a, float f, float* p) { p[0] = p[1] = p[2] = 1; return 1; }
void Mac_HDReset (const int* ids, int n) { }
void Mac_HDPrecache (const int* ids, int n)
{
    int i, w, h; unsigned* p; hdmaterial_t m;
    for (i=0 ; i<n ; i++) { HD_TexturePixels (ids[i], &p, &w, &h, &m); free (p); }
}
#endif

// T_SAY=frame:words, as if spoken. No microphone, voice or net in tests.

void Voz_Start (void) { }
int Voz_Hearing (void) { return 0; }
int Voz_Heard (char* o, int n) { if (!heard[0]) return 0; strcpy (o, heard); heard[0] = 0; return 1; }
void Voz_Say (const char* t) { if (getenv ("T_TALK")) printf ("VEGA %s\n", t); }
void Voz_Ask (const char* s, const char* w) { printf ("ESTADO t%d %s %s\n", leveltime, s, w); }
int Voz_Answer (char* t, int m) { return 0; }
int Voz_Meaning (const char* s, char* o, int n) { return 0; }
int Voz_Greeting (char* t, int n) { return 0; }
int Voz_Busy (void) { return 0; }
int Voz_Talking (void) { return 0; }
int Voz_Mic (void) { return 1; }
int Voz_Level (void) { return 3; }
int Voz_Partial (char* o, int n) { o[0] = 0; return 0; }
int Voz_Brain (void) { return getenv ("T_BRAIN") != NULL; }
void Voz_Mute (void) { }
void Voz_Stop (void) { }

int Mac_AudioInit (void) { return 0; }
void Mac_AudioShutdown (void) { }
int Mac_SfxStart (const unsigned char* d, int l, int r, float a, float b, float p) { return 0; }
void Mac_SfxUpdate (int h, float a, float b) { }
void Mac_SfxStop (int h) { }
int Mac_SfxPlaying (int h) { return 0; }
int Mac_SongLoad (const void* m, int l) { return 0; }
void Mac_SongPlay (int l) { }
void Mac_SongPause (int p) { }
void Mac_SongStop (void) { }
void Mac_SongVolume (float v) { }
void Mac_SongTick (void) { }
