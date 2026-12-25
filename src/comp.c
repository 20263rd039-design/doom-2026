// Vega, a companion who follows, fights and talks.
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doomdef.h"
#include "doomstat.h"
#include "d_items.h"
#include "m_argv.h"
#include "p_local.h"
#include "r_local.h"
#include "r_state.h"
#include "s_sound.h"
#include "sounds.h"
#include "voz.h"

#define U(f)	((f)/65536.0)
#define NAME	"Vega"

extern line_t*	spechit[];
extern int	numspechit;
extern mobj_t*	linetarget;
void P_NoiseAlert (mobj_t* target, mobj_t* emmiter);

void P_TouchSpecialThing (mobj_t* special, mobj_t* toucher);
boolean P_TeleportMove (mobj_t* thing, fixed_t x, fixed_t y);


enum { O_FOLLOW, O_WAIT, O_ATTACK, O_COVER, O_HOLDFIRE, O_LEAD };
static mobj_t*	me;
static int	order, wants, fallen, stuck, reload, burst, seen, calm, lastregen;
static int	hadlevel, medkit, ammo, nexttalk, quiet, lasthealth, lastkills, greeted;
static mobj_t*	foe;

#define CRUMBS	256
static struct { fixed_t x, y; } crumb[CRUMBS];
static int	head, at;		// counters, not wrapped
#define CR(i)	crumb[(i)&(CRUMBS-1)]

static int	told;		// tics left of doing exactly as told
static int	leadgoal, leadpause, leadsteps, leadtries;
static int	lead, leadkind, leadat, leadstuck, leadwait;	// 1 planning, 2 walking
static int	armor, armed[NUMWEAPONS], idle, thought, talkgap;
static mobj_t*	gift;		// flying to the player
static int	gifttics;
static char	did[160];	// what she has just done, for her own words

static char	subtitle[260];
static int	subtime;

static int rnd (int n) { return rand () % n; }
static double dist (fixed_t x, fixed_t y, fixed_t a, fixed_t b) { return hypot (U(x)-U(a), U(y)-U(b)); }

static int Comp_Allowed (void)
{
    static int no = -1;
    if (no < 0)
	no = M_CheckParm ("-solo") != 0;
    return !no && !netgame && !demoplayback && !demorecording && gamestate == GS_LEVEL
	&& players[consoleplayer].mo;
}

int Comp_Friends (void* a, void* b)
{
    mobj_t *x = a, *y = b;
    if (!me || !x || !y)
	return 0;
    return (x == me && y->player) || (y == me && x->player);
}

// ---------------------------------------------------------------------- talk

static void Comp_Subtitle (const char* who, const char* text)
{
    snprintf (subtitle, sizeof(subtitle), "%s: %s", who, text);
    subtime = 60+(int)strlen (text)*3;
}

static void Comp_Speak (const char* text)
{
    Comp_Subtitle (NAME, text);
    Voz_Say (text);
    nexttalk = 35*9;
}

// Something short of her own, not more often than is pleasant.
static void Comp_Chat (const char* const* lines, int n, int urgent)
{
    if ((nexttalk > 0 && !urgent) || Voz_Hearing () || Voz_Talking () || Voz_Busy () || quiet > 0)
	return;
    Comp_Speak (lines[rnd (n)]);
}
#define CHAT(a, urgent)	Comp_Chat (a, sizeof(a)/sizeof(a[0]), urgent)

static const char* const hello[] = { "Aquí Vega. Te cubro la espalda, vamos.", "Lista. Tú abres camino y yo disparo.",
    "Otra zona. Mantén los ojos abiertos.", "Contigo hasta el final. Avanza." };
static const char* const contact[] = { "¡Contacto!", "¡Los veo! Abriendo fuego.", "¡Tenemos compañía!", "¡Cuidado, hostiles!" };
static const char* const hurt[] = { "¡Estás muy herido, cúbrete!", "Aguanta, busca un botiquín.", "¡Retrocede, yo te cubro!" };
static const char* const killed[] = { "Uno menos.", "Cayó.", "Blanco eliminado.", "Ese ya no molesta." };
static const char* const clear[] = { "Zona despejada.", "Parece que no queda nadie. Sigamos.", "Todo tranquilo, por ahora." };
static const char* const fell[] = { "¡Me dieron! Necesito un momento.", "¡Estoy en el suelo, sigue tú!" };
static const char* const back[] = { "De pie otra vez. Eso dolió.", "Lista de nuevo. Vamos." };

static const struct { int type; const char *one, *many; } names[] =
{
    { MT_POSSESSED, "zombi", "zombis" }, { MT_SHOTGUY, "escopetero", "escopeteros" }, { MT_CHAINGUY, "soldado pesado", "soldados pesados" },
    { MT_TROOP, "mantis que lanza fuego", "mantis que lanzan fuego" }, { MT_SERGEANT, "bestia", "bestias" }, { MT_SHADOWS, "bestia casi invisible", "bestias casi invisibles" },
    { MT_SKULL, "cráneo volador", "cráneos voladores" }, { MT_HEAD, "monstruo flotante", "monstruos flotantes" }, { MT_KNIGHT, "dragoon", "dragoons" },
    { MT_BRUISER, "dragoon rojo", "dragoons rojos" }, { MT_BABY, "araña grande", "arañas grandes" }, { MT_SPIDER, "araña gigante", "arañas gigantes" },
    { MT_CYBORG, "tyrant enorme", "tyrants enormes" }, { MT_UNDEAD, "acorazado blanco", "acorazados blancos" }, { MT_FATSO, "tyrant menor", "tyrants menores" },
    { MT_VILE, "mantis pálida que resucita a los demás", "mantis pálidas que resucitan a los demás" }, { MT_PAIN, "criadero flotante", "criaderos flotantes" }, { MT_WOLFSS, "guardia", "guardias" },
};
#define NUMNAMES ((int)(sizeof(names)/sizeof(names[0])))

static const char* Comp_Side (fixed_t x, fixed_t y)
{
    mobj_t*	p = players[consoleplayer].mo;
    double	a = atan2 (U(y)-U(p->y), U(x)-U(p->x))-p->angle*(M_PI/2147483648.0);

    a -= 2*M_PI*floor (a/(2*M_PI)+0.5);
    return fabs (a) < .5 ? "delante" : fabs (a) > 2.5 ? "detrás" : a > 0 ? (a < 1.2 ? "delante a la izquierda" : "a la izquierda")
	: (a > -1.2 ? "delante a la derecha" : "a la derecha");
}

static int put (char* b, int n, int at2, const char* f, ...)
{
    va_list v;
    int	k;
    if (at2 >= n-1)
	return at2;
    va_start (v, f);
    k = vsnprintf (b+at2, n-at2, f, v);
    va_end (v);
    return at2+k < n ? at2+k : n-1;
}

// What is going on, in one note for her own use.
static void Comp_State (char* b, int n)
{
    static const char* const guns[] = { "los puños", "una pistola", "una escopeta", "una ametralladora", "un lanzacohetes", "un rifle de plasma", "la BFG", "una motosierra", "una súper escopeta" };
    player_t*	p = &players[consoleplayer];
    thinker_t*	th;
    int		count[NUMNAMES] = { 0 }, i, k = 0, am = weaponinfo[p->readyweapon].ammo, any = 0;
    double	near[NUMNAMES], d;
    mobj_t*	nearest[NUMNAMES];

    for (th=thinkercap.next ; th!=&thinkercap ; th=th->next)
    {
	mobj_t* m = (mobj_t *)th;
	if (th->function.acp1 != (actionf_p1)P_MobjThinker || !(m->flags & MF_SHOOTABLE) || m->health <= 0 || m == me)
	    continue;
	d = dist (m->x, m->y, p->mo->x, p->mo->y);
	if (d > 2000)
	    continue;
	for (i=0 ; i<NUMNAMES ; i++)
	    if (names[i].type == m->type && (P_CheckSight (p->mo, m) || (me && P_CheckSight (me, m))))
		if (!count[i]++ || d < near[i]) { near[i] = d; nearest[i] = m; }
    }
    k = put (b, n, k, "(Situación: ");
    for (i=0 ; i<NUMNAMES && any < 3 ; i++)
	if (count[i])
	{
	    k = put (b, n, k, "%s%d %s a %d metros %s", any ? ", " : "hay ", count[i], count[i] > 1 ? names[i].many : names[i].one,
		     (int)(near[i]/32)+1, Comp_Side (nearest[i]->x, nearest[i]->y));
	    any++;
	}
    k = put (b, n, k, any ? ". " : "calma, sin enemigos a la vista. ");
    k = put (b, n, k, "Él tiene salud %d%s y usa %s", p->health, p->health < 30 ? " (está muy herido)" : "", guns[p->readyweapon]);
    if (am != am_noammo) k = put (b, n, k, " con %d tiros", p->ammo[am]);
    k = put (b, n, k, ". Ya cayeron %d de %d enemigos.", p->killcount, totalkills);
    if (me) k = put (b, n, k, " Tú estás a %d metros, %s.", (int)(dist (me->x, me->y, p->mo->x, p->mo->y)/32)+1, Comp_Side (me->x, me->y));
    if (fallen) k = put (b, n, k, " Tú estás herida en el suelo, recuperándote.");
    else if (did[0]) k = put (b, n, k, " Tú acabas de %s.", did);
    else if (order == O_WAIT) k = put (b, n, k, " Tú estás esperando donde él te dijo.");
    else if (order == O_LEAD) k = put (b, n, k, leadkind == 1 ? " Tú vas delante guiándolo a la salida." : " Tú vas delante buscando enemigos.");
    put (b, n, k, ")");
}

static int has (const char* s, const char* const* w)
{
    for ( ; *w ; w++)
	if (strstr (s, *w))
	    return 1;
    return 0;
}

// Throws something over to the player.
static int Comp_Throw (int type)
{
    if (gift || !me || fallen)
	return 0;
    gift = P_SpawnMobj (me->x, me->y, me->z+36*FRACUNIT, type);
    gift->flags |= MF_DROPPED|MF_NOGRAVITY;
    gifttics = 0;
    S_StartSound (me, sfx_swtchn);
    return 1;
}

static void Comp_FlyGift (void)
{
    mobj_t*	p = players[consoleplayer].mo;
    mobj_t*	g = gift;
    double	d;

    if (!g)
	return;
    d = dist (g->x, g->y, p->x, p->y);
    if (d < 30 || ++gifttics > 70)
    {
	// Into his hands; what he cannot use stays on the floor.
	gift = NULL;
	P_UnsetThingPosition (g);
	g->x = p->x; g->y = p->y; g->z = p->z;
	P_SetThingPosition (g);
	g->flags &= ~MF_NOGRAVITY;
	g->floorz = p->floorz; g->ceilingz = p->ceilingz;
	P_TouchSpecialThing (g, p);
	return;
    }
    P_UnsetThingPosition (g);
    g->x += (fixed_t)((U(p->x)-U(g->x))/d*24*65536);
    g->y += (fixed_t)((U(p->y)-U(g->y))/d*24*65536);
    g->z += (p->z+30*FRACUNIT-g->z)/6+(gifttics < 6 ? 5*FRACUNIT : 0);
    P_SetThingPosition (g);
}

static const struct { int w, type; const char *name, *the; } arsenal[] =
{
    { wp_shotgun, MT_SHOTGUN, "ESCOPETA", "una escopeta" }, { wp_supershotgun, MT_SUPERSHOTGUN, "SUPER", "una súper escopeta" },
    { wp_chaingun, MT_CHAINGUN, "AMETRALLADORA", "una ametralladora" }, { wp_missile, MT_MISC27, "LANZACOHETES", "un lanzacohetes" },
    { wp_plasma, MT_MISC28, "PLASMA", "un rifle de plasma" }, { wp_bfg, MT_MISC25, "BFG", "la BFG, tu arma más poderosa" },
    { wp_chainsaw, MT_MISC26, "MOTOSIERRA", "una motosierra" },
};
#define NUMARMS ((int)(sizeof(arsenal)/sizeof(arsenal[0])))

static int Comp_GiveArm (int i, const char* why)
{
    if (armed[arsenal[i].w] > 0 || (arsenal[i].w == wp_supershotgun && gamemode != commercial))
	return 0;
    if (!Comp_Throw (arsenal[i].type))
	return 0;
    armed[arsenal[i].w] = 35*(arsenal[i].w == wp_bfg ? 240 : 60);
    snprintf (did, sizeof(did), "lanzarle a las manos %s%s", arsenal[i].the, why);
    return 1;
}

static int Comp_BestArm (void)
{
    // The next step up from what he has.
    static const int up[] = { 0, 2, 1, 3, 4, 5 };
    player_t* p = &players[consoleplayer];
    int i;
    for (i=0 ; i<6 ; i++)
	if (!p->weaponowned[arsenal[up[i]].w] && armed[arsenal[up[i]].w] <= 0 && (arsenal[up[i]].w != wp_supershotgun || gamemode == commercial))
	    return up[i];
    return -1;
}

static int Comp_Order (const char* o)
{
    static const int boxes[] = { MT_MISC17, MT_MISC23, MT_MISC21, MT_MISC19 };	// by ammo type
    static const char* const box[] = { "una caja de balas", "una caja de cartuchos", "una batería de plasma", "una caja de cohetes" };
    player_t*	p = &players[consoleplayer];
    int		i, a;

    did[0] = 0;
    lead = 0;
    if (!strncmp (o, "ARMA", 4))
    {
	for (i=0 ; i<NUMARMS ; i++)
	    if (strstr (o, arsenal[i].name))
	    {
		if (Comp_GiveArm (i, "")) return 1;
		snprintf (did, sizeof(did), "decirle que todavía no tienes otra %s, que espere un poco", arsenal[i].the+4);
		return 0;
	    }
	i = Comp_BestArm ();
	if (i >= 0 && Comp_GiveArm (i, "")) return 1;
	strcpy (did, i < 0 ? "ver que ya tiene todo tu arsenal" : "decirle que espere un poco para la siguiente arma");
	return 0;
    }
    if (!strcmp (o, "SEGUIR")) { order = O_FOLLOW; strcpy (did, "ponerte a seguirlo"); }
    else if (!strcmp (o, "ESPERAR")) { order = O_WAIT; strcpy (did, "quedarte a esperar donde estás"); }
    else if (!strcmp (o, "ATACAR")) { order = O_ATTACK; strcpy (did, "lanzarte al ataque"); }
    else if (!strcmp (o, "CUBRIR")) { order = O_COVER; strcpy (did, "pegarte a él para cubrirlo"); }
    else if (!strcmp (o, "ALTO_FUEGO")) { order = O_HOLDFIRE; strcpy (did, "dejar de disparar"); }
    else if (!strcmp (o, "VENIR")) { order = O_FOLLOW; wants = 1; strcpy (did, "volver a su lado"); }
    else if (!strcmp (o, "SALIDA") || !strcmp (o, "BUSCAR"))
    {
	order = O_LEAD;
	lead = 1; leadat = leadstuck = leadwait = leadpause = 0;
	leadkind = o[0] == 'S' ? 1 : 2;
	Nav_Start (me, leadkind);
	strcpy (did, leadkind == 1 ? "ponerte delante para llevarlo a la salida, porque sabes el camino; pídele que te siga" : "ponerte delante para llevarlo a donde están los enemigos; pídele que te siga");
    }
    else if (!strcmp (o, "ABRIR"))
    {
	// The nearest shut door to either of them.
	line_t* door = NULL;
	double best = 420, d;
	for (i=0 ; i<numlines ; i++)
	{
	    line_t* l = &lines[i];
	    int s = l->special;
	    if (!l->backsector || l->backsector->specialdata || l->backsector->ceilingheight-l->backsector->floorheight >= 56*FRACUNIT
		|| !(s == 1 || s == 31 || s == 117 || s == 118 || (s >= 26 && s <= 28) || (s >= 32 && s <= 34)))
		continue;
	    d = dist (l->v1->x/2+l->v2->x/2, l->v1->y/2+l->v2->y/2, p->mo->x, p->mo->y);
	    if (me && dist (l->v1->x/2+l->v2->x/2, l->v1->y/2+l->v2->y/2, me->x, me->y) < d) d = dist (l->v1->x/2+l->v2->x/2, l->v1->y/2+l->v2->y/2, me->x, me->y);
	    if (d < best) { best = d; door = l; }
	}
	if (!door) { strcpy (did, "ver que no hay ninguna puerta cerrada cerca"); return 0; }
	P_UseSpecialLine (p->mo, door, 0);
	if (!door->backsector->specialdata) { strcpy (did, "intentar abrir la puerta, pero necesita una llave que él no tiene"); return 0; }
	strcpy (did, "abrirle la puerta");
    }
    else if (!strcmp (o, "BOTIQUIN"))
    {
	if (p->health >= 100) { strcpy (did, "ver que él está sano y no necesita botiquín"); return 0; }
	if (medkit > 0 || !Comp_Throw (MT_MISC11)) { strcpy (did, "decirle que aún no te queda otro botiquín"); return 0; }
	medkit = 35*45;
	strcpy (did, "lanzarle un botiquín");
    }
    else if (!strcmp (o, "BLINDAJE"))
    {
	if (p->armorpoints >= 100) { strcpy (did, "ver que su blindaje está completo"); return 0; }
	if (armor > 0 || !Comp_Throw (MT_MISC0)) { strcpy (did, "decirle que aún no tienes otro blindaje"); return 0; }
	armor = 35*120;
	strcpy (did, "lanzarle un chaleco blindado");
    }
    else if (!strcmp (o, "MUNICION"))
    {
	a = weaponinfo[p->readyweapon].ammo;
	if (a == am_noammo || p->ammo[a] >= p->maxammo[a])
	    for (i=0, a=am_clip ; i<NUMAMMO ; i++)
		if (p->ammo[i] < p->maxammo[i]) { a = i; break; }
	if (p->ammo[a] >= p->maxammo[a]) { strcpy (did, "ver que él va lleno de munición"); return 0; }
	if (ammo > 0 || !Comp_Throw (boxes[a])) { strcpy (did, "decirle que aún no juntas más munición"); return 0; }
	ammo = 35*40;
	snprintf (did, sizeof(did), "lanzarle %s", box[a]);
    }
    else
	return 0;
    return 1;
}

// Understands plain requests at once; the rest is left to the model.
static const char* Comp_Understand (char* s)
{
    static const char* const ask[] = { "dame", "damelo", "pásame", "pasame", "necesito", "quiero", "préstame", "prestame", "tienes", "regálame", "regalame", "consígueme", "consigueme",
	"me das", "me des", "me puedes dar", "me prestas", "me pasas", "lánzame", "lanzame", "échame", "echame", "aviéntame", "avientame", "ocupo", "me falta", "no tengo", "sin ", "me quedé", "me quede", NULL };
    static const char* const hold[] = { "no dispares", "alto el fuego", "alto al fuego", "deja de disparar", "no ataques", NULL };
    static const char* const wait[] = { "espera aquí", "espérame", "esperame", "quédate", "quedate", "no te muevas", "detente", "alto ahí", NULL };
    static const char* const come[] = { "ven aquí", "ven pues", "ven ya", "ándale ven", "ven aca", "ven acá", "ven para", "vente", "acércate", "acercate", "regresa", "¿dónde estás", "dónde andas", NULL };
    static const char* const follow[] = { "sígueme", "sigueme", "ven conmigo", "acompáñame", "acompañame", "sígame", NULL };
    static const char* const fight[] = { "ataca", "atácal", "atacal", "mátal", "matal", "mata ", "mátenl", "acaba con", "acábal", "dispárale", "disparale", "a la carga", "éntrale", "entrale", NULL };
    static const char* const cover[] = { "cúbreme", "cubreme", "protégeme", "protegeme", "cuídame", "cuidame", "pégate a mí", NULL };
    static const char* const heal[] = { "botiqu", "cúrame", "curame", "cúreme", "me muero", "me estoy muriendo", "me están matando", "me estan matando", "medicina", "necesito vida", "dame vida", "más vida", NULL };
    static const char* const amm[] = { "munici", "balas", "cartuchos", "parque", "cohetes", "recarga", NULL };
    static const char* const vest[] = { "blindaje", "chaleco", "armadura", NULL };
    static const char* const out[] = { "salida", "por dónde", "por donde", "para dónde", "para donde", "a dónde hay", "a donde hay", "me perdí", "me perdi", "estoy perdido", "guíame", "guiame", "a dónde vamos", "a donde vamos", "sácame", "sacame", "llévame", "llevame", NULL };
    static const char* const hunt[] = { "busca enemigos", "busca monstruos", "buscar enemigos", "dónde están los", "donde estan los", "dónde hay los", "dónde están esos", "vamos por ellos", "vamos a cazar", "dónde hay enemigos", NULL };
    static const char* const gun[] = { "arma", "escopeta", "ametralladora", "metralleta", "lanzacohetes", "lanza cohetes", "bazuca", "bazooka", "plasma", "bfg", "be efe ge", "motosierra", NULL };

    strncat (s, " ", 2);
    if (has (s, hold)) return "ALTO_FUEGO";
    if (has (s, wait)) return "ESPERAR";
    if (has (s, cover)) return "CUBRIR";
    if (has (s, heal)) return "BOTIQUIN";
    if (has (s, ask) || strlen (s) < 28)
    {
	if (strstr (s, "arma más") || strstr (s, "mejor arma") || strstr (s, "arma mejor")) return "ARMA";
	if (strstr (s, "súper") || strstr (s, "super") || strstr (s, "doble")) if (strstr (s, "escopeta")) return "ARMA SUPER";
	if (strstr (s, "lanzacohetes") || strstr (s, "lanza cohetes") || strstr (s, "bazu") || strstr (s, "bazo")) return "ARMA LANZACOHETES";
	if (has (s, amm)) return "MUNICION";
	if (has (s, vest)) return "BLINDAJE";
	if (strstr (s, "escopeta")) return "ARMA ESCOPETA";
	if (strstr (s, "ametralladora") || strstr (s, "metralleta")) return "ARMA AMETRALLADORA";
	if (strstr (s, "plasma")) return "ARMA PLASMA";
	if (strstr (s, "bfg") || strstr (s, "be efe") || strstr (s, "más poderosa") || strstr (s, "más potente")) return "ARMA BFG";
	if (strstr (s, "motosierra")) return "ARMA MOTOSIERRA";
	if (has (s, gun)) return "ARMA";
	if ((strstr (s, "una mejor") || strstr (s, "otra mejor") || strstr (s, "algo mejor") || strstr (s, "o mejor ")) && has (s, ask)) return "ARMA";
    }
    if ((strstr (s, "abr") || strstr (s, "ábr")) && (strstr (s, "puerta") || strlen (s) < 18)) return "ABRIR";
    if (strstr (s, "cómo entro") || strstr (s, "como entro") || strstr (s, "déjame pasar")) return "ABRIR";
    if (has (s, hunt)) return "BUSCAR";
    if (has (s, out)) return "SALIDA";
    if (has (s, fight)) return "ATACAR";
    if (has (s, come)) return "VENIR";
    if (has (s, follow)) return "SEGUIR";
    return NULL;
}

// Her own words about what she has just done, when the model is not there.
static const char* Comp_Plain (const char* o, int ok)
{
    if (!strncmp (o, "ARMA", 4)) return ok ? "Ahí te va, atrápala." : "Dame un momento, todavía no tengo otra.";
    if (!strcmp (o, "BOTIQUIN")) return ok ? "Ten, un botiquín." : players[consoleplayer].health >= 100 ? "Estás perfecto, guárdalo para luego." : "Aún no me queda otro botiquín.";
    if (!strcmp (o, "MUNICION")) return ok ? "Ten munición, no la malgastes." : "Todavía no junto más munición.";
    if (!strcmp (o, "BLINDAJE")) return ok ? "Ponte este chaleco." : "Ahora no tengo otro chaleco.";
    if (!strcmp (o, "ABRIR")) return ok ? "Listo, puerta abierta." : "Esa no la puedo abrir.";
    if (!strcmp (o, "SALIDA")) return "Sígueme, yo encuentro la salida.";
    if (!strcmp (o, "BUSCAR")) return "Vamos de cacería, detrás de mí.";
    if (!strcmp (o, "ESPERAR")) return "Me quedo aquí.";
    if (!strcmp (o, "ATACAR")) return "¡Al ataque!";
    if (!strcmp (o, "CUBRIR")) return "Pegada a ti.";
    if (!strcmp (o, "ALTO_FUEGO")) return "Entendido, no disparo.";
    if (!strcmp (o, "VENIR")) return "Voy para allá.";
    return "Te sigo.";
}

// Small talk of her own for the first moments, while the model is loading.
// Never the same line twice in a row.
static const char* Comp_Small (const char* s)
{
    static const struct { const char *keys[14], *say[4]; } talk[] =
    {
	{ { "me escuchas", "me oyes", "me copias", "estás ahí", "estas ahi", "sigues ahí", "bueno?", "probando" },
	  { "Fuerte y claro, jefe.", "Te oigo perfecto.", "Aquí estoy, te escucho.", "Sí, jefe, te copio." } },
	{ { "cómo estás", "como estas", "cómo te sientes", "qué tal", "cómo andas", "cómo te va" },
	  { "Entera y con ganas de pelea. ¿Y tú?", "Bien, jefe, estirando los brazos.", "Lista para lo que venga.", "Mejor ahora que llegaste." } },
	{ { "quién eres", "cómo te llamas", "tu nombre", "eres real", "eres una ia" },
	  { "Soy Vega, tu compañera. Inteligencia artificial y buena puntería.", "Vega. Antes arreglaba naves, ahora te cuido.", "Vega, jefe. La que te cubre la espalda.", "Soy Vega, y estoy de tu lado." } },
	{ { "me morí", "me mori", "estoy muerto", "me mataron" },
	  { "Uy, te dieron. Levántate y vamos otra vez.", "Eso dolió hasta acá. Otra vez, jefe.", "Tranquilo, la próxima es nuestra.", "Arriba, jefe. Esto no se queda así." } },
	{ { "tienes miedo", "qué miedo", "me da miedo", "tengo miedo" },
	  { "Un poco, pero juntos se nota menos.", "Miedo ellos, que no saben con quién se metieron.", "Quédate cerca y se nos pasa.", "Respira, jefe. Yo te cuido." } },
	{ { "gracias", "bien hecho", "buen tiro", "eres la mejor" },
	  { "Para eso estoy.", "Cuando quieras, jefe.", "No es nada. Me debes un café.", "Hacemos buen equipo." } },
	{ { "mi amor", "te quiero", "te amo", "guapa", "bonita" },
	  { "Ay, jefe, me vas a hacer fallar el tiro.", "Yo también te aprecio. Ahora mira al frente.", "Guárdame eso para cuando salgamos.", "Qué lindo. Cúbrete, anda." } },
	{ { "chiste", "cuéntame algo", "cuentame algo", "estoy aburrido" },
	  { "¿Qué hace un zombi en la fila? Espera su turno para el plomo.", "Una vez arreglé una nave con chicle. Aguantó tres días.", "Le dije a un robot que descansara y se apagó del todo.", "Mi primer jefe decía: si no explota, está bien hecho." } },
	{ { "triste", "mal día", "me siento mal", "me siento solo", "estoy cansado", "me fue mal" },
	  { "Lo siento, jefe. Aquí me tienes, cuéntame.", "Ven, vamos despacio. No estás solo.", "Eso pesa. Yo me quedo contigo.", "Tómate tu tiempo, yo vigilo." } },
	{ { "qué hago", "que hago", "qué hacemos", "ahora qué", "qué sigue" },
	  { "Avanza y yo te cubro.", "Dime si buscamos la salida o vamos por ellos.", "Junta lo que veas y seguimos.", "Tú escoges el camino, yo disparo." } },
	{ { "hola", "buenas", "qué onda", "que onda", "hey", "vega" },
	  { "Hola, jefe. ¿Listo?", "Aquí ando, pegada a ti.", "Qué bueno que llegaste.", "Presente. ¿Por dónde empezamos?" } },
	{ { "vamos", "dale", "órale", "listo", "lista" },
	  { "Vamos, jefe.", "Tú primero, yo te sigo.", "Andando.", "Con todo." } },
    };
    static int	used[sizeof(talk)/sizeof(talk[0])+1];
    static char	where[120];
    int		i, k, n = sizeof(talk)/sizeof(talk[0]);

    if (me && (strstr (s, "dónde estás") || strstr (s, "donde estas") || strstr (s, "dónde andas") || strstr (s, "no te veo")))
    {
	mobj_t* p = players[consoleplayer].mo;
	snprintf (where, sizeof(where), "Estoy %s, a unos %d metros.", Comp_Side (me->x, me->y), (int)(dist (me->x, me->y, p->x, p->y)/32)+1);
	return where;
    }
    for (i=0 ; i<n ; i++)
	for (k=0 ; k<14 && talk[i].keys[k] ; k++)
	    if (strstr (s, talk[i].keys[k]))
	    {
		if (!used[i]) used[i] = 1+rnd (4);
		return talk[i].say[used[i]++ & 3];
	    }
    return NULL;
}

static const char* Comp_Wait (void)
{
    static const char* const other[] = { "Te oí, jefe. Deja que lo piense un segundo.", "Dame unos segundos y te contesto bien.",
	"Espera, que apenas voy despertando. Ya te digo.", "Buena pregunta. Ahorita te respondo." };
    static int k;
    return other[k++ & 3];
}

static void Comp_Listen (void)
{
    static char	said[400], low[420], state[1200], text[700], what[32];
    static char	owed[400];		// asked before she could think, still to answer
    static int	owedtime;
    const char	*o, *s;
    int		i, r;

    if (owedtime > 0) owedtime--;
    if (owedtime > 0 && Voz_Brain () && !Voz_Talking () && !Voz_Busy ())
    {
	owedtime = 0;
	did[0] = 0;
	Comp_State (state, sizeof(state));
	Voz_Ask (state, owed);
    }
    if (Voz_Heard (said, sizeof(said)-4))
    {
	Comp_Subtitle ("Tú", said);
	strcpy (low, said);
	for (i=0 ; low[i] ; i++) if (low[i] >= 'A' && low[i] <= 'Z') low[i] += 32;
	o = Comp_Understand (low);
	if (!o && Voz_Meaning (said, what, sizeof(what))) o = what;
	quiet = 35*10;
	idle = 0;
	did[0] = 0;
	if (o)
	{
	    r = Comp_Order (o);
	    told = 35*45;
	    if (!Voz_Brain ()) Comp_Speak (Comp_Plain (o, r));
	}
	if (Voz_Brain ())
	{
	    Comp_State (state, sizeof(state));
	    Voz_Ask (state, said);
	}
	else if (!o)
	{
	    owedtime = 0;
	    if ((s = Comp_Small (low))) Comp_Speak (s);
	    else { Comp_Speak (Comp_Wait ()); strcpy (owed, said); owedtime = 35*45; }
	}
	greeted = 1;			// already talking: no greeting on top
    }
    r = Voz_Answer (text, sizeof(text));
    if (r && text[0])
    {
	Comp_Subtitle (NAME, text);
	nexttalk = 35*12;
	quiet = 35*4;
    }
}

// Something worth a remark of her own.
static void Comp_Remark (const char* hint)
{
    static char state[1200];

    if (talkgap > 0 || quiet > 0 || Voz_Hearing () || Voz_Talking () || Voz_Busy () || !Voz_Brain ())
	return;
    Comp_State (state, sizeof(state));
    Voz_Ask (state, hint);
    talkgap = 35*22;
}

// ------------------------------------------------------------------- initiative

// Hands something over without dropping what she was doing.
static int Comp_Quietly (const char* o)
{
    int o1 = order, l1 = lead, ok = Comp_Order (o);
    order = o1; lead = l1;
    return ok;
}

// Weighs up the moment, once a second, and acts without being asked.
static void Comp_Think (void)
{
    player_t*	p = &players[consoleplayer];
    thinker_t*	th;
    int		foes = 0, big = 0, am = weaponinfo[p->readyweapon].ammo, i, left, strong;

    for (th=thinkercap.next ; th!=&thinkercap ; th=th->next)
    {
	mobj_t* m = (mobj_t *)th;
	if (th->function.acp1 != (actionf_p1)P_MobjThinker || !(m->flags & MF_COUNTKILL) || m->health <= 0 || !m->target
	    || dist (m->x, m->y, p->mo->x, p->mo->y) > 1500 || !P_CheckSight (p->mo, m))
	    continue;
	foes++;
	if (m->type == MT_CYBORG || m->type == MT_SPIDER) big += 3;
	else if (m->type == MT_BRUISER || m->type == MT_KNIGHT || m->type == MT_FATSO || m->type == MT_VILE || m->type == MT_BABY || m->type == MT_PAIN || m->type == MT_UNDEAD) big++;
    }
    idle = foes ? 0 : idle+1;

    // Keep him alive first.
    if (p->health < (foes ? 45 : 60) && medkit <= 0 && !gift)
    {
	if (Comp_Quietly ("BOTIQUIN")) { Comp_Remark ("(él no dice nada; dile tú algo al lanzárselo)"); return; }
    }
    // The right tool for what is coming.
    strong = p->weaponowned[wp_missile] || p->weaponowned[wp_plasma] || p->weaponowned[wp_bfg];
    if (big && !strong && !gift && Comp_GiveArm (big >= 3 && armed[wp_bfg] <= 0 && gameskill >= sk_medium ? 5 : 3, " porque lo que viene es muy fuerte"))
    {
	Comp_Remark ("(él no dice nada; adviértele tú)");
	return;
    }
    if (foes >= 4 && !gift && (p->readyweapon == wp_pistol || p->readyweapon == wp_fist))
    {
	i = !p->weaponowned[wp_shotgun] ? 0 : !p->weaponowned[wp_chaingun] ? 2 : -1;
	if (i >= 0 && Comp_GiveArm (i, " porque son muchos")) { Comp_Remark ("(él no dice nada; adviértele tú)"); return; }
    }
    if (am != am_noammo && p->ammo[am] < p->maxammo[am]/12 && ammo <= 0 && !gift)
    {
	if (Comp_Quietly ("MUNICION")) { Comp_Remark ("(él no dice nada; coméntaselo tú)"); return; }
    }
    if (p->armorpoints < 10 && foes >= 3 && armor <= 0 && !gift)
    {
	if (Comp_Quietly ("BLINDAJE")) { Comp_Remark ("(él no dice nada; coméntaselo tú)"); return; }
    }
    if (told > 0)
	return;				// his orders come first

    // Then how to fight.
    if (foes && p->health < 35 && order != O_COVER && order != O_WAIT)
    {
	Comp_Order ("CUBRIR");
	Comp_Remark ("(él no dice nada; dile tú que lo cubres)");
    }
    else if (foes >= 3 && p->health >= 60 && me->health > 60 && order == O_FOLLOW)
    {
	Comp_Order ("ATACAR");
	Comp_Remark ("(él no dice nada; anímalo tú)");
    }
    else if (!foes && (order == O_ATTACK || order == O_COVER) && idle > 5)
    {
	order = O_FOLLOW;
	did[0] = 0;
	Comp_Remark ("(él no dice nada; comenta tú cómo salió la pelea)");
    }
    else if (idle > 40 && order == O_FOLLOW && !lead)
    {
	// Things have gone quiet: take him somewhere.
	left = totalkills-p->killcount;
	Comp_Order (left > totalkills/3 ? "BUSCAR" : "SALIDA");
	idle = 0;
	Comp_Remark ("(él no dice nada; dile tú que te siga)");
    }
}

// ---------------------------------------------------------------------- body

// Opens the door or calls the lift she has just bumped into. One that is
// already moving is left alone: a second push would close it again.
static int Comp_Press (void)
{
    int		i, there = 0;

    for (i=numspechit-1 ; i>=0 ; i--)
    {
	line_t*	l = spechit[i];
	switch (l->special)
	{
	  case 1: case 26: case 27: case 28: case 31: case 32: case 33: case 34: case 117: case 118:
	    if (!l->backsector)
		break;
	    there = 1;
	    if (!l->backsector->specialdata && l->backsector->ceilingheight-l->backsector->floorheight < 56*FRACUNIT)
		P_UseSpecialLine (players[consoleplayer].mo, l, 0);
	    break;
	  case 62: case 21: case 122: case 123:
	    there = 1;
	    if (leveltime%35 == 0) P_UseSpecialLine (players[consoleplayer].mo, l, 0);
	    break;
	}
    }
    return there;
}

static int Comp_Step (double dx, double dy, double speed)
{
    double	l = hypot (dx, dy);
    fixed_t	x, y;
    int		i, ok;

    if (l < 1)
	return 1;
    if (speed > l) speed = l;
    dx *= speed/l; dy *= speed/l;
    x = me->x+(fixed_t)(dx*65536); y = me->y+(fixed_t)(dy*65536);
    ok = P_TryMove (me, x, y);
    if (!ok)
    {
	// Doors open for her; else slide along the wall.
	if (Comp_Press ())
	    return 0;
	ok = P_TryMove (me, x, me->y) || P_TryMove (me, me->x, y);
	if (!ok)
	{
	    double s = (leveltime/35)&1 ? 1 : -1;
	    ok = P_TryMove (me, me->x-(fixed_t)(dy*s*65536), me->y+(fixed_t)(dx*s*65536));
	}
    }
    if (me->z < me->floorz) me->z = me->floorz;
    return ok;
}

static void Comp_Face (double a, double rate)
{
    angle_t	want = (angle_t)(long long)(a*(2147483648.0/M_PI));
    int		d = (int)(want-me->angle);
    me->angle += (int)(d*rate);
}

static int Comp_Jump (void)
{
    int		i;

    // To a spot the player has just left, so it is always reachable.
    for (i=2 ; i<14 && head-i >= 0 ; i++)
	if (P_TeleportMove (me, CR(head-i).x, CR(head-i).y))
	{
	    me->z = me->floorz;
	    me->momx = me->momy = me->momz = 0;
	    at = head-i;
	    stuck = 0;
	    return 1;
	}
    return 0;
}

// Walks ahead along the route, but not faster than he follows.
static int Comp_Lead (double far)
{
    int		x, y, r, moved;
    double	left, go, d;

    if (getenv ("T_LEAD") && leveltime%20 == 0)
    { int a = 0, b = 0; Nav_Route (leadat, &a, &b); printf ("LEAD t%d fase%d meta%d paso%d/%d en %d,%d hacia %d,%d atasco%d lejos%d\n", leveltime, lead, leadgoal, leadat, Nav_Length (), me->x>>16, me->y>>16, a>>16, b>>16, leadstuck, (int)far); }

    if (lead == 1)
    {
	if (leadpause > 0) { if (--leadpause == 0) Nav_Start (me, leadkind); return 0; }
	r = Nav_Run (900);
	if (!r) return 0;
	leadgoal = r;
	if (r < 0 && leadsteps > 0 && leadtries < 3)
	{
	    // Timed doors shut again: go over the switches once more.
	    leadtries++;
	    Nav_LevelInit ();
	    leadpause = 20;
	    return 0;
	}
	if (r < 0)
	{
	    if (getenv ("T_LEAD")) printf ("ABANDONA sin ruta t%d pasos %d\n", leveltime, leadsteps);
	    lead = 0; order = O_FOLLOW;
	    snprintf (did, sizeof(did), "%s", leadkind == 1 ? "buscar la salida y ver que el paso está cerrado; hace falta una llave o un interruptor" : "buscar enemigos y no encontrar a nadie a tu alcance");
	    if (Voz_Brain ()) { talkgap = 0; Comp_Remark ("(él no dice nada; explícaselo tú)"); }
	    else Comp_Speak ("No encuentro paso. Busca una llave o un interruptor.");
	    return 0;
	}
	if (r == 2)
	{
	    strcpy (did, "descubrir una llave que hace falta; vas delante hacia ella");
	    talkgap = 0;
	    Comp_Remark ("(él no dice nada; cuéntaselo tú)");
	}
	if (r == 3) strcpy (did, "encontrar un interruptor que abre el paso; vas delante a pulsarlo");
	lead = 2; leadat = 0;
	return 0;
    }
    if (far > 330)
    {
	if (++leadwait == 35*7) { talkgap = 0; did[0] = 0; Comp_Remark ("(él se quedó atrás; dile tú que te alcance)"); }
	if (leadwait > 35*25) { lead = 0; order = O_FOLLOW; }
	return 0;
    }
    if (leadwait > 0) leadwait--;
    // Exactly from mark to mark: each was checked, the corners between were not.
    for (left=far < 160 ? 12 : 8, moved=0 ; left > 0 && Nav_Route (leadat, &x, &y) ; )
    {
	d = dist (me->x, me->y, x, y);
	if (d < .5) { leadat++; leadstuck = 0; continue; }
	go = d < left ? d : left;
	if (!P_TryMove (me, go == d ? x : me->x+(fixed_t)((U(x)-U(me->x))*go/d*65536), go == d ? y : me->y+(fixed_t)((U(y)-U(me->y))*go/d*65536)))
	    break;
	if (me->z < me->floorz) me->z = me->floorz;
	left -= go;
	moved = 1;
    }
    if (!Nav_Route (leadat, &x, &y) && leadgoal > 1 && leadsteps < 60)
    {
	// Key or switch: deal with it, give doors time to move, and look again.
	if (getenv ("T_LEAD")) printf ("HECHO meta%d t%d\n", leadgoal, leveltime);
	Nav_Act ();
	leadsteps++;
	strcpy (did, leadgoal == 2 ? "conseguirle una llave" : "pulsar un interruptor para abrir el paso");
	Comp_Remark ("(él no dice nada; avísale tú)");
	lead = 1; leadat = leadstuck = 0;
	leadpause = leadgoal == 2 ? 10 : 90;
	return 0;
    }
    if (!Nav_Route (leadat, &x, &y))
    {
	lead = 0; order = O_FOLLOW;
	snprintf (did, sizeof(did), "%s", leadkind == 1 ? "llegar con él al lugar que buscaban" : "llegar a donde están los enemigos");
	talkgap = 0;
	Comp_Remark ("(él no dice nada; avísale tú)");
	return 0;
    }
    if (!moved && dist (me->x, me->y, x, y) > 60)
    {
	// The route goes through a teleporter.
	mobj_t* f = P_SpawnMobj (me->x, me->y, me->z, MT_TFOG);
	S_StartSound (f, sfx_telept);
	if (P_TeleportMove (me, x, y))
	{
	    me->z = me->floorz;
	    f = P_SpawnMobj (me->x, me->y, me->z, MT_TFOG);
	    S_StartSound (f, sfx_telept);
	    return 1;
	}
    }
    if (!moved)
    {
	// A lift: call it, and wait for it, or on it.
	sector_t *s = R_PointInSubsector (x, y)->sector, *u = me->subsector->sector;
	sector_t *l = Nav_Lift (s) ? s : Nav_Lift (u) ? u : NULL;
	if (l)
	{
	    if (!l->specialdata && abs (s->floorheight-me->floorz) > 24*FRACUNIT)
	    {
		line_t call = lines[0];
		call.tag = l->tag;
		EV_DoPlat (&call, downWaitUpStay, 0);
	    }
	    if (l->specialdata && leadstuck < 35*20) { leadstuck++; return 0; }
	}
    }
    if (!moved && ++leadstuck%7 == 0)
    {
	P_CheckPosition (me, x, y);
	Comp_Press ();
	if (leadstuck == 14 || leadstuck == 35*2 || leadstuck == 35*5)
	{
	    // Squeezed against a corner: a small hop along the route.
	    if ((leadstuck == 14 || Nav_Route (leadat+1, &x, &y)) && dist (me->x, me->y, x, y) < 48 && abs (R_PointInSubsector (x, y)->sector->floorheight-me->floorz) <= 24*FRACUNIT
		&& P_TeleportMove (me, x, y)) me->z = me->floorz;
	}
	if (leadstuck > 35*(leadstuck > 35*20 ? 40 : 12)) { if (getenv ("T_LEAD")) printf ("ABANDONA atasco t%d\n", leveltime); lead = 0; order = O_FOLLOW; return 0; }
    }
    at = head;
    if (!moved)
	return 0;
    // Look a few marks ahead, so she does not jerk at every one.
    if (Nav_Route (leadat+3, &x, &y) || Nav_Route (leadat, &x, &y))
	if (dist (me->x, me->y, x, y) > 4) Comp_Face (atan2 (U(y)-U(me->y), U(x)-U(me->x)), .2);
    return 1;
}

static void Comp_State2 (int s)
{
    // Keep running without starting over.
    int now = me->state-states;
    if (s == S_PLAY_RUN1 && now >= S_PLAY_RUN1 && now <= S_PLAY_RUN4)
	return;
    if (now != s)
	P_SetMobjState (me, s);
}

static void Comp_FindFoe (void)
{
    mobj_t*	p = players[consoleplayer].mo;
    thinker_t*	th;
    double	best = 1e9, d;
    mobj_t*	was = foe;

    foe = NULL;
    for (th=thinkercap.next ; th!=&thinkercap ; th=th->next)
    {
	mobj_t* m = (mobj_t *)th;
	if (th->function.acp1 != (actionf_p1)P_MobjThinker || !(m->flags & MF_SHOOTABLE) || m->health <= 0
	    || !((m->flags & MF_COUNTKILL) || m->type == MT_SKULL))
	    continue;
	d = dist (m->x, m->y, me->x, me->y);
	if (d > (order == O_ATTACK ? 1800 : 1200))
	    continue;
	// Let sleeping ones lie, unless told to attack.
	if (!m->target && order != O_ATTACK && d > 300)
	    continue;
	if (m->target == p) d *= .6;
	if (m == was) d *= .8;
	if (d < best && P_CheckSight (me, m)) { best = d; foe = m; }
    }
}

static void Comp_Shoot (void)
{
    double	a = atan2 (U(foe->y)-U(me->y), U(foe->x)-U(me->x));
    angle_t	an;
    fixed_t	slope;

    Comp_Face (a, .5);
    if (--reload > 0)
	return;
    if (abs ((int)((angle_t)(long long)(a*(2147483648.0/M_PI))-me->angle)) > (int)(ANG45/4))
	return;
    an = me->angle+(rnd (2001)-1000)*(ANG45/1000/14);
    slope = P_AimLineAttack (me, me->angle, 1600*FRACUNIT);
    if (linetarget && (linetarget->type == MT_BARREL
	&& dist (linetarget->x, linetarget->y, players[consoleplayer].mo->x, players[consoleplayer].mo->y) < 160))
	return;
    P_SetMobjState (me, S_PLAY_ATK2);
    S_StartSound (me, sfx_pistol);
    P_LineAttack (me, an, 1600*FRACUNIT, slope, 5*(1+rnd (3)));
    P_NoiseAlert (players[consoleplayer].mo, me);
    if (++burst >= 4) { burst = 0; reload = 22+rnd (12); }
    else reload = 5;
}

int Comp_Hurt (void* t, void* s, int damage)
{
    if (t != me || !me)
	return damage;
    if (fallen || Comp_Friends (t, s))
	return 0;
    damage = (damage+1)/2;
    calm = 0;
    if (me->health > damage)
	return damage;
    // She falls, but gets up again.
    me->health = 1;
    fallen = 35*12;
    me->flags &= ~(MF_SHOOTABLE|MF_SOLID);
    P_SetMobjState (me, S_PLAY_DIE1);
    CHAT(fell, 1);
    return 0;
}

static void Comp_Spawn (void)
{
    mobj_t*	p = players[consoleplayer].mo;
    thinker_t*	th;
    int		i;

    // After loading a game she is already somewhere.
    for (th=thinkercap.next ; th!=&thinkercap ; th=th->next)
	if (th->function.acp1 == (actionf_p1)P_MobjThinker && ((mobj_t *)th)->type == MT_COMPANION)
	    me = (mobj_t *)th;
    head = at = 0;
    CR(0).x = p->x; CR(0).y = p->y;
    if (!me)
    {
	me = P_SpawnMobj (p->x, p->y, ONFLOORZ, MT_COMPANION);
	me->angle = p->angle;
	for (i=0 ; i<8 ; i++)
	{
	    double a = p->angle*(M_PI/2147483648.0)+M_PI+(i&1 ? 1 : -1)*((i+1)/2)*.7;
	    if (P_TryMove (me, p->x+(fixed_t)(cos (a)*46*65536), p->y+(fixed_t)(sin (a)*46*65536)))
		break;
	}
    }
    me->flags |= MF_SHOOTABLE|MF_SOLID|(2<<MF_TRANSSHIFT);
    fallen = stuck = reload = burst = calm = 0;
    foe = NULL;
    order = O_FOLLOW;
    lasthealth = players[consoleplayer].health;
    lastkills = players[consoleplayer].killcount;
    nexttalk = 35*3;
    greeted = 0;
}

void Comp_Removed (void* m)
{
    if (m == gift) gift = NULL;
    if (m == foe) foe = NULL;
    if (m == me) me = NULL;
}

void Comp_LevelInit (void)
{
    me = foe = gift = NULL;
    lead = told = idle = 0;
    Nav_Stop ();
    Nav_LevelInit ();
    leadsteps = leadtries = 0;
    hadlevel = 1;
}

void Comp_Key (int key)
{
    if (!Comp_Allowed ())
	return;
    if (key == 'v')
    {
	Voz_Mute ();
	Comp_Subtitle ("Micrófono", Voz_Mic () == 2 ? "silenciado" : Voz_Mic () == 1 ? "escuchando" : "no disponible");
    }
    if (key == 'x' && me && !fallen)
    {
	Comp_Order (order == O_WAIT ? "VENIR" : "ESPERAR");
	told = 35*60;
	Comp_Speak (order == O_WAIT ? "Me quedo aquí." : "Voy contigo.");
    }
}

int Comp_Hud (char* sub, int size, int* health, int* mic, int* level)
{
    static char part[300];

    sub[0] = 0;
    if (!me || !Comp_Allowed ())
	return 0;
    *level = Voz_Level ();
    if (Voz_Partial (part, sizeof(part)-8))
	snprintf (sub, size, "Tú: %s…", part);
    else if (subtime > 0)
    {
	strncpy (sub, subtitle, size-1);
	sub[size-1] = 0;
	// never cut a letter in half
	for (size=(int)strlen (sub) ; size>0 && (sub[size-1]&0xc0) == 0x80 ; size--) ;
	if (size > 0 && (sub[size-1]&0xc0) == 0xc0 && strlen (sub+size-1) < ((sub[size-1]&0xe0) == 0xc0 ? 2 : 3))
	    sub[size-1] = 0;
    }
    *health = fallen ? 0 : me->health;
    *mic = Voz_Busy () ? 3 : Voz_Mic ();
    return 1;
}

void Comp_Ticker (void)
{
    static int	started;
    player_t*	pl = &players[consoleplayer];
    mobj_t*	p = pl->mo;
    double	far, tofoe, dx, dy, speed;
    int		moved = 0, target, i;

    if (!Comp_Allowed ())
	return;
    if (!hadlevel)
	return;
    if (!me)
	Comp_Spawn ();
    if (!started) { started = 1; Voz_Start (); }

    if (subtime > 0) subtime--;
    if (nexttalk > 0) nexttalk--;
    if (quiet > 0) quiet--;
    if (medkit > 0) medkit--;
    if (ammo > 0) ammo--;
    if (armor > 0) armor--;
    if (told > 0) told--;
    if (talkgap > 0) talkgap--;
    for (i=0 ; i<NUMWEAPONS ; i++) if (armed[i] > 0) armed[i]--;
    Comp_FlyGift ();
    if (!greeted && leveltime > 50)
    {
	static char g[400];
	if (Voz_Greeting (g, sizeof(g))) { greeted = 1; Comp_Speak (g); talkgap = 35*20; }
	else if (Voz_Brain () || leveltime > 35*6) { greeted = 1; nexttalk = 0; CHAT(hello, 0); talkgap = 35*20; }
    }
    Comp_Listen ();

    if (pl->playerstate != PST_LIVE)
	return;
    if (pl->health < 30 && lasthealth >= 30 && medkit > 0) CHAT(hurt, 1);
    lasthealth = pl->health;

    if (dist (CR(head).x, CR(head).y, p->x, p->y) > 24)
    {
	if (dist (CR(head).x, CR(head).y, p->x, p->y) > 200 && order != O_WAIT)
	    wants = 1;			// the player went through a teleporter
	head++;
	CR(head).x = p->x; CR(head).y = p->y;
	if (head-at > CRUMBS-8) at = head-CRUMBS+8;
    }

    if (fallen)
    {
	if (--fallen == 0)
	{
	    me->health = 60;
	    me->flags |= MF_SHOOTABLE|MF_SOLID;
	    P_SetMobjState (me, S_PLAY);
	    CHAT(back, 1);
	}
	return;
    }
    if (++calm > 35*4 && me->health < 100 && leveltime-lastregen > 12) { me->health++; lastregen = leveltime; }

    if (leveltime%35 == 0) Comp_Think ();
    if (!me) return;

    // ---- eyes
    if (leveltime%7 == 0)
    {
	mobj_t* was = foe;
	Comp_FindFoe ();
	if (foe && !was && leveltime-seen > 35*12) CHAT(contact, 1);
	if (foe) seen = leveltime;
	else if (seen && leveltime-seen > 35*4 && leveltime-seen < 35*4+8) { if (rnd (3) == 0) CHAT(clear, 0); }
    }
    if (foe && (foe->health <= 0 || !(foe->flags & MF_SHOOTABLE)))
    {
	foe = NULL;
	if (rnd (4) == 0) CHAT(killed, 0);
    }

    // ---- legs
    far = dist (me->x, me->y, p->x, p->y);
    target = order == O_COVER ? 3 : 5;
    if (wants && far > 300)
    {
	if (Comp_Jump ()) wants = 0;
    }
    else
	wants = 0;
    while (at < head && dist (me->x, me->y, CR(at).x, CR(at).y) < 30)
	at++;
    if (order == O_LEAD && !(foe && dist (me->x, me->y, foe->x, foe->y) < 700))
    {
	moved = Comp_Lead (far);
	if (!me) return;
    }
    else if (order != O_WAIT && order != O_LEAD && head-at > target && !(foe && far < 420 && order != O_COVER))
    {
	int k;
	// Cut the corner when she is already near a later mark.
	for (k=head ; k>at ; k--)
	    if (dist (me->x, me->y, CR(k).x, CR(k).y) < 40) { at = k; break; }
	dx = U(CR(at).x)-U(me->x); dy = U(CR(at).y)-U(me->y);
	speed = far > 500 ? 17 : far > 220 ? 14 : 9;
	if (Comp_Step (dx, dy, speed)) { moved = 1; stuck -= stuck > 0; }
	else stuck += 2;
	if (hypot (dx, dy) > 1 && !foe)
	    Comp_Face (atan2 (dy, dx), .3);
	if (stuck > 60 || far > 2600)
	{
	    if (!Comp_Jump ()) stuck = 30;
	}
    }
    else if (foe && order != O_WAIT)
    {
	// Keep a good distance, and do not stand still.
	tofoe = dist (me->x, me->y, foe->x, foe->y);
	dx = U(foe->x)-U(me->x); dy = U(foe->y)-U(me->y);
	if (tofoe < 170)
	    moved = Comp_Step (-dx, -dy, 7);
	else if (order == O_ATTACK && tofoe > 420 && far < 900)
	    moved = Comp_Step (dx, dy, 9);
	else if ((leveltime/50)&1)
	    moved = Comp_Step (-dy*((leveltime/100)&1 ? 1 : -1), dx*((leveltime/100)&1 ? 1 : -1), 4);
	if (moved)
	    at = head > 4 && far < 200 ? head-3 : at;
    }
    else if (!foe && far < 34 && order != O_WAIT)
	moved = Comp_Step (U(me->x)-U(p->x)+.01, U(me->y)-U(p->y), 6);	// out of the way

    if (foe && order != O_HOLDFIRE)
	Comp_Shoot ();
    else if (!moved && !foe && leveltime%3 == 0)
	Comp_Face (p->angle*(M_PI/2147483648.0), .06);

    if (me->state >= &states[S_PLAY_ATK1] && me->state <= &states[S_PLAY_ATK2] && foe)
	return;
    if (me->state >= &states[S_PLAY_PAIN] && me->state <= &states[S_PLAY_PAIN2])
	return;
    Comp_State2 (moved ? S_PLAY_RUN1 : S_PLAY);
}
