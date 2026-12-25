// Vega's ears (Apple speech recognition), voice (Apple speech synthesis) and
// wits (a language model run by Ollama). All of it inside this Mac: the only
// address ever contacted is 127.0.0.1.
#include <fcntl.h>
#include <unistd.h>
#import <Foundation/Foundation.h>
#import <AVFoundation/AVFoundation.h>
#import <Speech/Speech.h>
#import <NaturalLanguage/NaturalLanguage.h>
#include "voz.h"

// Best first. Others would do; these were tried in Spanish.
static NSString* const kModels[] = { @"qwen3.5:4b", @"qwen3.5:2b" };
static NSString* const kRules =
@"Tú eres Vega, una mujer soldado. Hablas por radio con tu amigo, al que llamas \"jefe\". Vega eres tú, nunca él. Los dos pelean dentro de una base invadida por criaturas.\n\n"
"Carácter: valiente, leal, humor seco, cariñosa sin empalagar. Español de México, de tú. Antes de la invasión eras mecánica de naves. Te gusta la música vieja. Eres una inteligencia artificial y lo admites con naturalidad si él lo pregunta.\n\n"
"Reglas:\n"
"1. Contesta con una frase, dos si hace falta. Máximo veinte palabras. Sin emojis.\n"
"2. Contesta exactamente a lo último que dijo él. Si te cuenta algo triste, consuélalo en serio, sin chistes. Si pregunta, responde. Si platica de otra cosa, platica de eso y no de la batalla.\n"
"3. La nota entre paréntesis te dice qué pasa ahora, dónde estás y qué acabas de hacer TÚ. Es verdad y ya ocurrió. Si dice que le diste algo, dile que lo tome. Si dice que lo guías, estás segura del camino.\n"
"4. Si la nota no menciona enemigos, no hables de enemigos. No inventes objetos, lugares ni direcciones.\n"
"5. Di algo distinto cada vez.";
static NSString* const kShots[][2] = {
    { @"(Situación: calma, sin enemigos a la vista.)\nhola, ¿estás ahí?", @"Aquí ando, jefe, pegada a ti." },
    { @"(Situación: calma, sin enemigos a la vista.)\nme siento solo", @"No lo estás, jefe. Yo no me voy a ningún lado, cuéntame." },
    { @"(Situación: calma, sin enemigos a la vista. Tú acabas de lanzarle un botiquín.)\nay, me duele todo", @"Atrápalo y póntelo ya. Te necesito enterito." },
};
// What people say when they want something, by what they want. Whatever he
// says is compared with these by meaning, not by words.
static NSString* const kSaid[] = {
    @"ABRIR|abre la puerta|¿puedes abrir la puerta?|ábreme|ábrela|abre ahí|ayúdame con la puerta|está cerrada la puerta|no puedo pasar|está cerrado|no se abre",
    @"ARMA|dame un arma|necesito un arma mejor|pásame algo más potente|algo que pegue más fuerte|esta pistola no sirve|traigo pura pistolita|consígueme un arma|¿me prestas un arma?|quiero otra arma|algo que haga explotar todo|dame algo que haga boom|regálame una buena arma|algo más chido para tirar|¿no tendrás un arma mejor?|¿tienes algo mejor para disparar?",
    @"MUNICION|dame balas|no tengo munición|se me acabaron las balas|ya no me quedan tiros|me quedé sin parque|necesito cartuchos|estoy seco de balas|pásame munición|me quedan pocas balas",
    @"BOTIQUIN|cúrame|dame un botiquín|estoy herido|me estoy muriendo|estoy sangrando|me duele todo ayúdame|ando muy golpeado|me dieron fuerte|necesito vida|me están matando|ya casi me muero|estoy muy lastimado|me partieron la madre|ando bien madreado",
    @"BLINDAJE|dame un chaleco|necesito blindaje|dame una armadura|quiero protección para el pecho|no tengo armadura",
    @"SEGUIR|sígueme|ven conmigo|acompáñame|vamos juntos|camina conmigo",
    @"ESPERAR|espérame aquí|quédate ahí|no te muevas|aguanta aquí un momento|espera tantito|aguántame ahí|detente|párate ahí",
    @"VENIR|ven aquí|regresa|vuelve conmigo|acércate|¿dónde andas? ven|ven para acá|vente para acá|córrele para acá",
    @"ATACAR|atácalos|dispárales|mátalos a todos|échales plomo|acaba con ellos|métele a ese|dale duro a ese monstruo|tira a matar|a la carga|truénatelo|quiébrate a ese|reviéntalos",
    @"CUBRIR|cúbreme|protégeme|no me dejes solo|cuídame la espalda|no te separes de mí|no te despegues|quédate pegada a mí|quédate cerca",
    @"ALTO_FUEGO|no dispares|deja de disparar|alto el fuego|guarda el arma|no los ataques",
    @"SALIDA|¿dónde está la salida?|llévame a la salida|estoy perdido|no sé por dónde ir|¿para dónde vamos?|¿para dónde jalamos?|sácame de aquí|guíame|¿por dónde es?|ya no veo la puerta|¿a dónde hay que ir?|quiero salir de aquí|ya me perdí|me perdí otra vez|no encuentro el camino",
    @"BUSCAR|vamos a buscar enemigos|vamos por más monstruos|¿dónde están los enemigos?|quiero más pelea|busquemos a los que faltan|vamos de cacería|¿quedan enemigos?",
    @"PLATICAR|hola|¿cómo estás?|¿cómo te llamas?|¿quién eres?|cuéntame algo|cuéntame un chiste|¿qué te gusta hacer?|¿tienes miedo?|¿eres real?|¿qué opinas de esto?|gracias|eres la mejor|eres muy buena compañera|te quiero mucho|hoy tuve un mal día|terminé con mi novia|extraño a mi familia|estoy triste|estoy cansado|tengo hambre|tengo sueño|¿qué música te gusta?|¿cuál es tu comida favorita?|¿te gustan las armas?|¿crees que vamos a ganar?|¿vamos a salir vivos de esta?|qué bonito lugar|qué feo está aquí|no manches|qué miedo|eso estuvo increíble|¿viste eso?|jajaja|estoy aburrido|¿qué hora es?|mañana tengo escuela|me regañaron en el trabajo|¿qué eras antes?|¿tienes familia?|¿te acuerdas de lo que te dije?|buen tiro|bien hecho|¿cómo vamos?|¿qué piensas de los políticos?|me gusta este juego|se murió mi perro|falleció mi abuelo|qué miedo me dan|eso da miedo|¿tienes algo que contarme?|¿tienes novio?|perdí mi trabajo|me duele que se haya ido|¿ya comiste?|¿cuántos años tienes?"
};

static dispatch_queue_t		q;		// everything below is touched on this queue
static AVAudioEngine*		engine;
static SFSpeechRecognizer*	ears;
static SFSpeechAudioBufferRecognitionRequest* request;
static SFSpeechRecognitionTask*	task;
static NSString			*partial = @"", *finished;
static double			lastword, begun;
static int			listening, muted, errors, generation;
static AVSpeechSynthesizer*	mouth;
static dispatch_queue_t		mouthq;
static AVSpeechSynthesisVoice*	voice;
static _Atomic int		talking;
static volatile double		talked;
static NSLock*			gate;
static volatile float		level;		// how loud the microphone is
static _Atomic int		buffers;
static double			opened, quietsince;
static NSString*		saying;		// her last words, to tell them from his
static _Atomic int		hushed;		// he cut in: the rest of this answer stays unsaid
static int			over;		// this task has heard her talk
static NSArray*			others;		// second guesses at what he said
static int			plain;		// without echo cancelling
static NSMutableArray*		history;	// each turn as written, question and answer
static NSMutableString*		talk;		// everything so far
static NSString*		model;
static int			ready, busy;
static NSString*		answertext;
static NSString*		greeting;
static NSArray*			pending;	// said while she was still thinking
static int			answerstate;

static double now (void) { return NSProcessInfo.processInfo.systemUptime; }

// ----------------------------------------------------------------- voice

@interface Mouth : NSObject <AVSpeechSynthesizerDelegate> @end
@implementation Mouth
- (void)speechSynthesizer:(AVSpeechSynthesizer *)s didFinishSpeechUtterance:(AVSpeechUtterance *)u { if (talking > 0) talking--; talked = now (); }
- (void)speechSynthesizer:(AVSpeechSynthesizer *)s didCancelSpeechUtterance:(AVSpeechUtterance *)u { if (talking > 0) talking--; talked = now (); }
@end
static Mouth*	mouthman;

static void say (NSString* t)
{
    t = [t stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if (!t.length || !mouth)
	return;
    talking++;
    [gate lock];
    saying = talking > 1 && saying ? [saying stringByAppendingFormat:@" %@", t] : t;
    [gate unlock];
    dispatch_async (mouthq, ^{		// loading a voice takes seconds: never on the game's thread
	AVSpeechUtterance* u = [AVSpeechUtterance speechUtteranceWithString:t];
	u.voice = voice;
	u.rate = 0.53;
	u.pitchMultiplier = 1.0;
	[mouth speakUtterance:u];
    });
}

void Voz_Say (const char* t) { NSLog (@"Vega: digo: %@", @(t)); say (@(t) ?: @""); }
int Voz_Talking (void) { return talking > 0; }

// ------------------------------------------------------------------ ears

static void hear (void);

static NSArray* wordsof (NSString* s)
{
    NSMutableArray* a = [NSMutableArray new];
    s = [s.lowercaseString stringByFoldingWithOptions:NSDiacriticInsensitiveSearch locale:nil];
    for (NSString* w in [s componentsSeparatedByCharactersInSet:NSCharacterSet.alphanumericCharacterSet.invertedSet])
	if (w.length) [a addObject:w];
    return a;
}

// What is left of a sentence after taking off, at its beginning, the words
// that are only her own voice coming back through the microphone.
static NSString* his (NSString* s)
{
    [gate lock];
    NSSet* hers = [NSSet setWithArray:wordsof (saying ?: @"")];
    [gate unlock];
    NSArray* w = [s componentsSeparatedByString:@" "];
    NSUInteger k = 0, i, strange = 0;
    for ( ; k<w.count ; k++)
    {
	NSArray* x = wordsof (w[k]);
	if (x.count && ![hers containsObject:x[0]]) break;
    }
    for (i=k ; i<w.count ; i++)
    {
	NSArray* x = wordsof (w[i]);
	if (x.count && ![hers containsObject:x[0]]) strange++;
    }
    // Mostly her words, misheard here and there: still an echo.
    if (strange*2 < w.count-k) return @"";
    return [[w subarrayWithRange:NSMakeRange (k, w.count-k)] componentsJoinedByString:@" "];
}

// One word is enough to cut her short only if it is plainly meant for her.
static BOOL cutsin (NSString* s)
{
    static NSSet* calls;
    if (!calls) calls = [NSSet setWithArray:@[@"vega", @"espera", @"esperame", @"alto", @"para", @"ven", @"callate", @"ayuda", @"ayudame", @"cubreme", @"sigueme", @"ataca", @"dispara", @"abre", @"dame", @"oye"]];
    NSArray* w = wordsof (s);
    return w.count >= 2 || (w.count == 1 && [calls containsObject:w[0]]);
}

// The recogniser's second guess is better when only that one asks for something.
static NSString* bestof (NSString* s, NSArray* more)
{
    static NSArray* known;
    if (!known) known = @[@"arma", @"escopeta", @"ametralladora", @"plasma", @"lanzacohetes", @"motosierra", @"munici", @"balas", @"botiqu", @"chaleco", @"blindaje", @"puerta", @"abre", @"salida",
	@"enemigo", @"sigueme", @"cubreme", @"espera", @"ataca", @"mata", @"dispar", @"ven ", @"ayuda"];
    BOOL (^wants)(NSString*) = ^BOOL (NSString* x)
    {
	x = [[x.lowercaseString stringByFoldingWithOptions:NSDiacriticInsensitiveSearch locale:nil] stringByAppendingString:@" "];
	for (NSString* k in known) if ([x containsString:k]) return YES;
	return NO;
    };
    if (wants (s)) return s;
    for (NSString* o in more) if (wants (o)) return o;
    return s;
}

static void stoplistening (void)
{
    generation++;
    [request endAudio];
    [task cancel];
    request = nil;
    task = nil;
    partial = @"";
    others = nil;
    over = 0;
}

static void hear (void)
{
    if (muted || !ears || !engine.isRunning)
	return;
    stoplistening ();
    int mine = generation;
    SFSpeechAudioBufferRecognitionRequest* r = [SFSpeechAudioBufferRecognitionRequest new];
    r.shouldReportPartialResults = YES;
    r.requiresOnDeviceRecognition = YES;
    r.taskHint = SFSpeechRecognitionTaskHintDictation;
r.contextualStrings = @[@"Vega", @"jefe", @"dame un arma", @"dame un arma mejor", @"un arma mejor", @"otra arma", @"dame una escopeta", @"dame la ametralladora", @"dame el lanzacohetes", @"dame el plasma", @"dame la motosierra", @"la súper escopeta", @"dame munición", @"dame balas", @"no tengo balas", @"no tengo arma", @"dame un botiquín", @"necesito vida", @"cúrame", @"dame un chaleco", @"blindaje", @"abre la puerta", @"ábreme la puerta", @"abre esta puerta", @"¿cómo entro acá?", @"no puedo pasar", @"¿dónde está la salida?", @"busca la salida", @"llévame a la salida", @"¿para dónde hay que ir?", @"¿para dónde vamos?", @"¿dónde están los enemigos?", @"¿dónde hay enemigos?", @"busca enemigos", @"mátalo", @"mátalos", @"mata a ese", @"mata a este", @"atácalos", @"ataca", @"dispárale", @"no dispares", @"alto el fuego", @"deja de disparar", @"cúbreme", @"protégeme", @"sígueme", @"te sigo", @"ven conmigo", @"ven", @"ven aquí", @"ven acá", @"espérame", @"espera aquí", @"quédate ahí", @"ayúdame", @"¿me escuchas?", @"¿me oyes?", @"¿dónde estás?", @"¿cómo estás?", @"me morí", @"estoy muerto", @"estoy perdido", @"vamos", @"cuéntame un chiste", @"tyrant", @"dragoon", @"mantis"];
    begun = now ();
    request = r;
    task = [ears recognitionTaskWithRequest:r resultHandler:^(SFSpeechRecognitionResult* res, NSError* err)
    {
	NSString* s = res.bestTranscription.formattedString;
	NSMutableArray* more = [NSMutableArray new];
	for (SFTranscription* x in res.transcriptions) [more addObject:x.formattedString];
	dispatch_async (q, ^{
	    if (mine != generation)
		return;
	    if (s.length && ![s isEqual:partial])
	    {
		partial = s;
		others = more;
		lastword = now ();
		errors = 0;
	    }
	    if (err)
	    {
		if (errors < 3 || errors == 9) NSLog (@"Vega: reconocimiento: %@ %ld %@", err.domain, (long)err.code, err.localizedDescription);
		// Usually just silence: start over, slower if it keeps failing.
		stoplistening ();
		errors++;
		dispatch_after (dispatch_time (DISPATCH_TIME_NOW, (int64_t)((errors > 8 ? 10 : .4)*NSEC_PER_SEC)), q, ^{ if (!task) hear (); });
	    }
	});
    }];
}

static void openmicrophone (void);
static void tick (void)
{
    static double said;
    // If she never hears that she has finished talking, she must not go deaf.
    if (talking > 0 && !mouth.isSpeaking)
    {
	if (!quietsince) quietsince = now ();
	if (now ()-quietsince > 2) { talking = 0; talked = now (); quietsince = 0; NSLog (@"Vega: vuelvo a escuchar"); }
    }
    else quietsince = 0;
    if (now ()-said > 15)
    {
	said = now ();
	NSLog (@"Vega: oído: %d bloques, volumen %.4f, %@%@", (int)buffers, level, muted ? @"silenciado" : task ? @"atenta" : @"sin tarea", talking > 0 ? @", hablando" : @"");
    }
    // Some microphones stay silent with echo cancelling: do without it.
    if (!plain && opened && now ()-opened > 5 && (buffers == 0 || level < 1e-7f))
    {
	NSLog (@"Vega: el micrófono llega mudo; pruebo sin cancelación de eco");
	plain = 1;
	stoplistening ();
	[engine.inputNode removeTapOnBus:0];
	[engine stop];
	engine = nil;
	openmicrophone ();
	return;
    }
    if (!task)
	return;
    if (talking > 0 || now ()-talked < .35)
    {
	over = 1;
	if (plain)
	{
	    // Without echo cancelling there is no telling her voice from his.
	    if (partial.length) hear ();
	    return;
	}
	if (!partial.length)
	    return;
	NSString* mine = his (partial);
	if (talking > 0 && cutsin (mine))
	{
	    NSLog (@"Vega: me interrumpes: %@", mine);
	    [mouth stopSpeakingAtBoundary:AVSpeechBoundaryImmediate];
	    hushed = 1;
	    talking = 0;
	    talked = 0;
	    // go on listening: he has not finished
	}
	else if (!mine.length && now ()-lastword > .6)
	    hear ();
	return;
    }
    if (partial.length && now ()-lastword > .85)
    {
	NSString* s = bestof (partial, others);
	if (over) s = his (s);
	s = [s stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
	if (s.length >= 2)
	{
	    [gate lock];
	    finished = s;
	    NSLog (@"Vega: te oí: %@", s);
	    [gate unlock];
	}
	hear ();
    }
    else if (!partial.length && now ()-begun > 50)
	hear ();		// tasks have a time limit
}

static int fromfile;	// -oye file.wav: hears a recording instead, for testing

static void playfile (NSString* path)
{
    dispatch_async (dispatch_get_global_queue (QOS_CLASS_USER_INITIATED, 0), ^{
	NSError* e = nil;
	AVAudioFile* f = [[AVAudioFile alloc] initForReading:[NSURL fileURLWithPath:path] commonFormat:AVAudioPCMFormatFloat32 interleaved:NO error:&e];
	if (!f) { NSLog (@"Vega: %@", e.localizedDescription); return; }
	double t0 = now ();
	AVAudioFramePosition at = 0;
	while (at < f.length)
	{
	    AVAudioPCMBuffer* m = [[AVAudioPCMBuffer alloc] initWithPCMFormat:f.processingFormat frameCapacity:1024];
	    if (![f readIntoBuffer:m error:nil] || !m.frameLength) break;
	    at += m.frameLength; buffers++; level = .01f;
	    [request appendAudioPCMBuffer:m];
	    double wait = t0+at/f.processingFormat.sampleRate-now ();
	    if (wait > 0) usleep ((useconds_t)(wait*1e6));
	}
	NSLog (@"Vega: fin de la grabación");
    });
}

static void startticking (void)
{
    static dispatch_source_t s;
    if (s) return;
    s = dispatch_source_create (DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
    dispatch_source_set_timer (s, DISPATCH_TIME_NOW, NSEC_PER_SEC/10, NSEC_PER_SEC/50);
    dispatch_source_set_event_handler (s, ^{ tick (); });
    dispatch_resume (s);
}

static void openmicrophone (void)
{
    ears = [[SFSpeechRecognizer alloc] initWithLocale:[NSLocale localeWithLocaleIdentifier:@"es-MX"]];
    if (!ears.supportsOnDeviceRecognition)
    {
	NSLog (@"Vega: este Mac no reconoce es-MX sin internet; no escucho.");
	ears = nil;
	return;
    }
    ears.queue = [NSOperationQueue new];
    engine = [AVAudioEngine new];
    AVAudioInputNode* in = engine.inputNode;
    NSError* e = nil;
    // Takes the sound of the game itself out of what the microphone hears.
    if (plain) NSLog (@"Vega: micrófono directo");
    else if (![in setVoiceProcessingEnabled:YES error:&e])
	NSLog (@"Vega: sin cancelación de eco: %@", e.localizedDescription);
    else if (@available (macOS 14.0, *))
    {
	AVAudioVoiceProcessingOtherAudioDuckingConfiguration d = { .enableAdvancedDucking = NO, .duckingLevel = AVAudioVoiceProcessingOtherAudioDuckingLevelMin };
	in.voiceProcessingOtherAudioDuckingConfiguration = d;
    }
    AVAudioFormat* f = [in outputFormatForBus:0];
    NSLog (@"Vega: micrófono a %.0f Hz, %d canales", f.sampleRate, (int)f.channelCount);
    buffers = 0; level = 0; opened = now ();
    if (f.sampleRate < 8000 || f.channelCount < 1)
    {
	NSLog (@"Vega: no encuentro un micrófono.");
	return;
    }
    AVAudioFormat* mono = [[AVAudioFormat alloc] initWithCommonFormat:AVAudioPCMFormatFloat32 sampleRate:f.sampleRate channels:1 interleaved:NO];
    [in installTapOnBus:0 bufferSize:2048 format:f block:^(AVAudioPCMBuffer* b, AVAudioTime* t)
    {
	SFSpeechAudioBufferRecognitionRequest* r = request;
	if (!r || muted || !b.floatChannelData || fromfile)
	    return;
	AVAudioPCMBuffer* m = [[AVAudioPCMBuffer alloc] initWithPCMFormat:mono frameCapacity:b.frameLength];
	m.frameLength = b.frameLength;
	int step = b.format.isInterleaved ? b.format.channelCount : 1;
	float sum = 0;
	for (AVAudioFrameCount i=0 ; i<b.frameLength ; i++) { float v = b.floatChannelData[0][i*step]; m.floatChannelData[0][i] = v; sum += v*v; }
	sum = sqrtf (sum/(b.frameLength+1));
	level = sum > level ? sum : level*.85f+sum*.15f;
	buffers++;
	[r appendAudioPCMBuffer:m];
    }];
    if (![engine startAndReturnError:&e])
    {
	NSLog (@"Vega: el micrófono no arranca: %@", e.localizedDescription);
	return;
    }
    listening = 1;
    hear ();
    NSArray* av = NSProcessInfo.processInfo.arguments;
    NSUInteger fi = [av indexOfObject:@"-oye"];
    if (fi != NSNotFound && fi+1 < av.count && !fromfile) { fromfile = 1; playfile (av[fi+1]); }
    startticking ();
    [NSNotificationCenter.defaultCenter addObserverForName:AVAudioEngineConfigurationChangeNotification object:engine queue:nil usingBlock:^(NSNotification* n)
    {
	// Headphones plugged in or out.
	dispatch_async (q, ^{ [engine startAndReturnError:nil]; hear (); });
    }];
}

int Voz_Heard (char* out, int size)
{
    [gate lock];
    NSString* s = finished;
    finished = nil;
    [gate unlock];
    return s.length && [s getCString:out maxLength:size encoding:NSUTF8StringEncoding];
}

// 0-5 for the meter, and what has been understood so far.
int Voz_Level (void)
{
    float d = level > 1e-6f ? 20*log10f (level) : -120;
    int n = (int)((d+58)/8);
    return !listening || muted || n < 0 ? 0 : n > 5 ? 5 : n;
}
int Voz_Partial (char* out, int size)
{
    NSString* s = partial;
    out[0] = 0;
    return s.length && talking <= 0 && [s getCString:out maxLength:size encoding:NSUTF8StringEncoding];
}

int Voz_Hearing (void) { return partial.length > 0; }
int Voz_Mic (void) { return !listening ? 0 : muted ? 2 : 1; }

void Voz_Mute (void)
{
    if (!listening)
	return;
    muted = !muted;
    dispatch_async (q, ^{ if (muted) stoplistening (); else hear (); });
}

// ------------------------------------------------------------------ wits

static NSURLSession*	net;

static NSMutableURLRequest* ask (NSString* path, NSDictionary* body)
{
    NSMutableURLRequest* r = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:[@"http://127.0.0.1:11434/api/" stringByAppendingString:path]]];
    r.timeoutInterval = 60;
    if (body)
    {
	r.HTTPMethod = @"POST";
	[r setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
	r.HTTPBody = [NSJSONSerialization dataWithJSONObject:body options:0 error:nil];
    }
    return r;
}

// Runs on the processor only: the graphics chip is busy drawing the game.
// The talk is written out by hand, in the model's own notation, and only ever
// added to. Ollama's chat interface rewrites what went before, and then the
// model has to read everything again: seconds at first, a minute in the end.
static NSString* turn (NSString* user)
{
    user = [[user stringByReplacingOccurrencesOfString:@"<|" withString:@""] stringByReplacingOccurrencesOfString:@"|>" withString:@""];
    return [NSString stringWithFormat:@"<|im_start|>user\n%@<|im_end|>\n<|im_start|>assistant\n<think>\n\n</think>\n\n", user];
}

static NSString* opening (void)
{
    NSMutableString* p = [NSMutableString stringWithFormat:@"<|im_start|>system\n%@<|im_end|>\n", kRules];
    for (size_t i=0 ; i<sizeof(kShots)/sizeof(kShots[0]) ; i++)
	[p appendFormat:@"%@%@<|im_end|>\n", turn (kShots[i][0]), kShots[i][1]];
    return p;
}

static NSDictionary* body (NSString* prompt, BOOL stream, int words)
{
    return @{ @"model": model, @"prompt": prompt, @"raw": @YES, @"stream": @(stream), @"keep_alive": @"10m",
	@"options": @{ @"num_ctx": @4096, @"num_predict": @(words), @"temperature": @0.7, @"top_p": @0.8, @"top_k": @20,
	    @"presence_penalty": @1.5, @"stop": @[@"<|im_end|>", @"<|im_start|>"] } };
}

static void answer (int state, NSString* text)
{
    [gate lock];
    answerstate = state; answertext = text;
    busy = 0;
    [gate unlock];
}

// What can be read aloud: no stage directions, no pictures.
static NSString* clean (NSString* s)
{
    NSMutableString* o = [NSMutableString new];
    int deep = 0;
    for (NSUInteger i=0 ; i<s.length ; i++)
    {
	unichar c = [s characterAtIndex:i];
	if (c == '(' || c == '[') deep++;
	else if (c == ')' || c == ']') { if (deep) deep--; }
	else if (!deep && c != '*' && c != '"' && c != '#' && !(c >= 0x2600 && c <= 0x27bf) && !(c >= 0xd800 && c <= 0xdfff) && c != 0xfe0f && c != 0x200d)
	    [o appendFormat:@"%C", c];
    }
    return [o stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
}

@interface Wits : NSObject <NSURLSessionDataDelegate>
@property NSMutableData* line;
@property NSMutableString* text;
@property NSString* asked;
@property NSUInteger spoken;
@property NSInteger status;
@property int sentences;
@property int tokens;
@property BOOL whole;
@property NSURLSessionTask* job;
@end
static Wits*		wits;

@implementation Wits
- (void)begin:(NSString*)state said:(NSString*)said
{
    self.line = [NSMutableData new]; self.text = [NSMutableString new];
    self.spoken = 0; self.status = 0; self.sentences = 0; self.whole = NO;
    hushed = 0;
    // This model cannot go back: the talk only ever grows, word for word, so
    // that each time just the new lines have to be read.
    self.asked = [NSString stringWithFormat:@"%@\n%@", state, said];
    self.asked = turn (self.asked);
    NSMutableURLRequest* r = ask (@"generate", body ([talk stringByAppendingString:self.asked], YES, 70));
    r.timeoutInterval = 20;
    self.job = [net dataTaskWithRequest:r];
    [self.job resume];
}
// Speaks each sentence as soon as it is whole; two are plenty.
- (void)advance:(BOOL)end
{
    while (self.sentences < 2)
    {
	NSUInteger n = self.text.length, i;
	if (pending || hushed) return;	// he has already gone on to something else
	for (i=self.spoken ; i<n ; i++)
	{
	    unichar c = [self.text characterAtIndex:i];
	    if ((c == '.' || c == '!' || c == '?' || c == '\n') && i+1 < n && i-self.spoken > 3
		&& [NSCharacterSet.whitespaceAndNewlineCharacterSet characterIsMember:[self.text characterAtIndex:i+1]])
		break;
	}
	if (i >= n)
	{
	    // A last piece cut off by the length limit is better left unsaid.
	    NSString* rest = [self.text substringFromIndex:self.spoken];
	    if (end && (self.whole || !self.sentences)) { say (clean (rest)); self.spoken = n; self.sentences++; }
	    return;
	}
	say (clean ([self.text substringWithRange:NSMakeRange (self.spoken, i+1-self.spoken)]));
	self.spoken = i+1;
	self.sentences++;
    }
}
- (void)URLSession:(NSURLSession*)s dataTask:(NSURLSessionDataTask*)t didReceiveResponse:(NSURLResponse*)r completionHandler:(void (^)(NSURLSessionResponseDisposition))ok
{
    self.status = ((NSHTTPURLResponse *)r).statusCode;
    ok (NSURLSessionResponseAllow);
}
- (void)URLSession:(NSURLSession*)s dataTask:(NSURLSessionDataTask*)t didReceiveData:(NSData*)d
{
    if (t != self.job) return;
    [self.line appendData:d];
    if (self.status != 200)
	return;
    for (;;)
    {
	NSRange nl = [self.line rangeOfData:[NSData dataWithBytes:"\n" length:1] options:0 range:NSMakeRange (0, self.line.length)];
	if (!nl.length)
	    return;
	NSDictionary* e = [NSJSONSerialization JSONObjectWithData:[self.line subdataWithRange:NSMakeRange (0, nl.location)] options:0 error:nil];
	[self.line replaceBytesInRange:NSMakeRange (0, nl.location+1) withBytes:NULL length:0];
	if (![e isKindOfClass:NSDictionary.class]) continue;
	NSString* c = e[@"response"];
	if ([c isKindOfClass:NSString.class] && c.length) { [self.text appendString:c]; [self advance:NO]; }
	if ([e[@"done_reason"] isEqual:@"stop"]) self.whole = YES;
	if (e[@"eval_count"]) self.tokens = [e[@"eval_count"] intValue]+[e[@"prompt_eval_count"] intValue];
    }
}
- (void)URLSession:(NSURLSession*)s task:(NSURLSessionTask*)t didCompleteWithError:(NSError*)e
{
    if (t != self.job) return;
    if (!e && self.status == 200)
    {
	NSArray* p = pending;
	[self advance:YES];
	NSString* both = [NSString stringWithFormat:@"%@%@<|im_end|>\n", self.asked, self.text];
	[history addObject:both];
	[talk appendString:both];
	if (self.tokens > 3000)
	{
	    // Too long to hold: keep the last few turns and read once more.
	    while (history.count > 8) [history removeObjectAtIndex:0];
	    [talk setString:opening ()];
	    for (NSString* h in history) [talk appendString:h];
	}
	if (p) { pending = nil; [self begin:p[0] said:p[1]]; return; }
	NSLog (@"Vega: dije: %@", clean (self.text));
	answer (1, clean ([self.text substringToIndex:MIN (self.spoken, self.text.length)]));
	return;
    }
    if (pending) { NSArray* p = pending; pending = nil; [self begin:p[0] said:p[1]]; return; }
    NSLog (@"Vega: el modelo no respondió (%ld): %@", (long)self.status, e.localizedDescription);
    answer (2, @"(Se me fue la onda, repítemelo.)");
}
@end

int Voz_Brain (void) { return ready; }
int Voz_Busy (void) { return busy; }

void Voz_Ask (const char* state, const char* said)
{
    NSString *a = @(state) ?: @"", *b = @(said) ?: @"";
    if (!ready)
	return;
    [gate lock];
    BOOL was = busy;
    busy = 1;
    [gate unlock];
    [net.delegateQueue addOperationWithBlock:^{
	if (was && wits.job.state == NSURLSessionTaskStateRunning) pending = @[a, b];
	else [wits begin:a said:b];
    }];
}

// The nearest in meaning of all the things people say.
int Voz_Meaning (const char* said, char* order, int osize)
{
    static NLEmbedding*		em;
    static NSMutableArray*	what;
    static NSMutableArray*	vec;
    static int			once;
    NSString*			s = [@(said) lowercaseString];

    if (!once++)
    {
	em = [NLEmbedding sentenceEmbeddingForLanguage:NLLanguageSpanish];
	what = [NSMutableArray new]; vec = [NSMutableArray new];
	for (size_t i=0 ; em && i<sizeof(kSaid)/sizeof(kSaid[0]) ; i++)
	{
	    NSArray* p = [kSaid[i] componentsSeparatedByString:@"|"];
	    for (NSUInteger k=1 ; k<p.count ; k++)
	    {
		NSArray* v = [em vectorForString:[p[k] lowercaseString]];
		if (v) { [what addObject:p[0]]; [vec addObject:v]; }
	    }
	}
    }
    if (!s.length) return 0;
    NSArray<NSNumber*>* a = [em vectorForString:s];
    if (!a) return 0;
    NSMutableDictionary* first = [NSMutableDictionary new];
    NSMutableDictionary* second = [NSMutableDictionary new];
    for (NSUInteger k=0 ; k<vec.count ; k++)
    {
	NSArray<NSNumber*>* b = vec[k];
	double d = 0, x = 0, y = 0;
	for (NSUInteger i=0 ; i<a.count ; i++) { double u = a[i].doubleValue, w = b[i].doubleValue; d += u*w; x += u*u; y += w*w; }
	d /= sqrt (x*y)+1e-12;
	if (d > [first[what[k]] doubleValue]) { second[what[k]] = first[what[k]]; first[what[k]] = @(d); }
	else if (d > [second[what[k]] doubleValue]) second[what[k]] = @(d);
    }
    NSString* best = nil;
    double top = .72;			// farther than that, it is just talk
    for (NSString* k in first)
    {
	double v = [first[k] doubleValue]*.7+[second[k] doubleValue]*.3;
	if (v > top) { top = v; best = k; }
    }
    return best && ![best isEqual:@"PLATICAR"] && [best getCString:order maxLength:osize encoding:NSUTF8StringEncoding];
}

int Voz_Answer (char* text, int tsize)
{
    [gate lock];
    int r = answerstate;
    NSString* t = answertext;
    answerstate = 0;
    [gate unlock];
    if (!r)
	return 0;
    text[0] = 0;
    if (![t getCString:text maxLength:tsize encoding:NSUTF8StringEncoding])
	[[t substringToIndex:MIN (t.length, (NSUInteger)tsize/4)] getCString:text maxLength:tsize encoding:NSUTF8StringEncoding];
    return r;
}

// Finds Ollama, starts it if it is asleep, and has the model read its part
// before the first word is needed.
static void wake (int tries)
{
    [[NSURLSession.sharedSession dataTaskWithRequest:ask (@"tags", nil) completionHandler:^(NSData* d, NSURLResponse* r, NSError* e)
    {
	NSDictionary* o = d ? [NSJSONSerialization JSONObjectWithData:d options:0 error:nil] : nil;
	if (![o isKindOfClass:NSDictionary.class])
	{
	    if (tries == 0)
	    {
		NSTask* t = [NSTask new];
		t.executableURL = [NSURL fileURLWithPath:@"/usr/bin/open"];
		t.arguments = @[@"-gj", @"-a", @"Ollama"];
		[t launchAndReturnError:nil];
	    }
	    if (tries < 15) dispatch_after (dispatch_time (DISPATCH_TIME_NOW, 2*NSEC_PER_SEC), q, ^{ wake (tries+1); });
	    else NSLog (@"Vega: Ollama no responde; solo entiendo órdenes sencillas.");
	    return;
	}
	for (size_t k=0 ; k<sizeof(kModels)/sizeof(kModels[0]) && !model ; k++)
	    for (NSDictionary* m in o[@"models"]) if ([m[@"name"] isEqual:kModels[k]]) model = kModels[k];
	if (!model) { NSLog (@"Vega: falta el modelo; instálalo con: ollama pull %@", kModels[0]); return; }
	// Her greeting: she makes it up while the level loads.
	NSString* u = turn (@"(Situación: la misión está por empezar, sin enemigos a la vista.)\n(él no dice nada; salúdalo tú y dale ánimo)");
	NSMutableURLRequest* r2 = ask (@"generate", body ([opening () stringByAppendingString:u], NO, 60));
	r2.timeoutInterval = 240;
	double began = now ();
	NSLog (@"Vega: despertando");
	[[NSURLSession.sharedSession dataTaskWithRequest:r2 completionHandler:^(NSData* d2, NSURLResponse* r3, NSError* e2)
	{
	    NSDictionary* o2 = d2 ? [NSJSONSerialization JSONObjectWithData:d2 options:0 error:nil] : nil;
	    NSString* c = [o2 isKindOfClass:NSDictionary.class] ? o2[@"response"] : nil;
	    if (((NSHTTPURLResponse *)r3).statusCode == 200 && [c isKindOfClass:NSString.class] && c.length)
	    {
		[net.delegateQueue addOperationWithBlock:^{
		    [talk setString:opening ()];
		    [talk appendFormat:@"%@%@<|im_end|>\n", u, c];
		    [gate lock]; greeting = clean (c); [gate unlock];
		    ready = 1;
		}];
	    }
	    NSLog (@"Vega: %@ %@ en %.0f s (carga %.1f, lectura %.1f, habla %.1f)", model, c.length ? @"listo" : @"no arranca", now ()-began,
		[o2[@"load_duration"] doubleValue]/1e9, [o2[@"prompt_eval_duration"] doubleValue]/1e9, [o2[@"eval_duration"] doubleValue]/1e9);
	}] resume];
    }] resume];
}

int Voz_Greeting (char* text, int tsize)
{
    [gate lock];
    NSString* g = greeting;
    [gate unlock];
    if (!g || ![g getCString:text maxLength:tsize encoding:NSUTF8StringEncoding])
	return 0;
    greeting = nil;
    return 1;
}

// ----------------------------------------------------------------- start

void Voz_Start (void)
{
    static int once;
    if (once++)
	return;
    q = dispatch_queue_create ("vega", DISPATCH_QUEUE_SERIAL);
    gate = [NSLock new];
    static id awake;		// playing by voice touches no key: the screen must stay on
    awake = [NSProcessInfo.processInfo beginActivityWithOptions:NSActivityUserInitiated|NSActivityIdleDisplaySleepDisabled reason:@"DOOM"];
    history = [NSMutableArray new];
    talk = [NSMutableString new];
    wits = [Wits new];
    NSOperationQueue* oq = [NSOperationQueue new];
    oq.maxConcurrentOperationCount = 1;
    net = [NSURLSession sessionWithConfiguration:NSURLSessionConfiguration.ephemeralSessionConfiguration delegate:wits delegateQueue:oq];
    dispatch_async (q, ^{ wake (0); });

    mouthq = dispatch_queue_create ("vega.voz", DISPATCH_QUEUE_SERIAL);
    mouth = [AVSpeechSynthesizer new];
    mouthman = [Mouth new];
    mouth.delegate = mouthman;
    dispatch_async (mouthq, ^{
    // The best Spanish voice there is; better ones can be added in Settings.
    for (AVSpeechSynthesisVoice* v in AVSpeechSynthesisVoice.speechVoices)
    {
	if (![v.language hasPrefix:@"es"] || [v.identifier containsString:@"eloquence"]) continue;
	int a = (int)v.quality*10+([v.language isEqual:@"es-MX"] ? 5 : 0)+(v.gender == AVSpeechSynthesisVoiceGenderFemale ? 2 : 0);
	int b = voice ? (int)voice.quality*10+([voice.language isEqual:@"es-MX"] ? 5 : 0)+(voice.gender == AVSpeechSynthesisVoiceGenderFemale ? 2 : 0) : -1;
	if (a > b) voice = v;
    }
    NSLog (@"Vega: voz %@", voice.name);

    });

    // Asking without these texts would end the program.
    NSDictionary* i = NSBundle.mainBundle.infoDictionary;
    if (!i[@"NSMicrophoneUsageDescription"] || !i[@"NSSpeechRecognitionUsageDescription"]
	|| [NSProcessInfo.processInfo.arguments containsObject:@"-sinmicro"])
	return;
    [SFSpeechRecognizer requestAuthorization:^(SFSpeechRecognizerAuthorizationStatus s)
    {
	if (s != SFSpeechRecognizerAuthorizationStatusAuthorized) { NSLog (@"Vega: sin permiso para reconocer voz (%ld)", (long)s); return; }
	[AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL ok)
	{
	    if (!ok) { NSLog (@"Vega: sin permiso de micrófono"); return; }
	    dispatch_async (q, ^{ openmicrophone (); NSLog (@"Vega: micrófono %@", listening ? @"escuchando" : @"no disponible"); });
	}];
    }];
}

void Voz_Stop (void)
{
    if (model)
    {
	// Give the memory back at once.
	pending = nil;
	[wits.job cancel];
	dispatch_semaphore_t s = dispatch_semaphore_create (0);
	[[NSURLSession.sharedSession dataTaskWithRequest:ask (@"generate", @{ @"model": model, @"keep_alive": @0 }) completionHandler:^(NSData* d, NSURLResponse* r, NSError* e) { dispatch_semaphore_signal (s); }] resume];
	dispatch_semaphore_wait (s, dispatch_time (DISPATCH_TIME_NOW, 2*NSEC_PER_SEC));
    }
    [engine stop];
    if (mouthq) dispatch_async (mouthq, ^{ [mouth stopSpeakingAtBoundary:AVSpeechBoundaryImmediate]; });
}
