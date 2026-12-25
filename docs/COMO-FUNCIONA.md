# Cómo funciona

[← Volver a la portada](../README.md)

## Las piezas

| Pieza | Archivos | Qué hace |
|---|---|---|
| Juego original | `src/*.c` (menos los de abajo) | Reglas, enemigos, mapas y partidas guardadas de 1997, adaptados a 64 bits |
| Mac | `mac_video.m`, `mac_audio.c`, `i_*.c` | Ventana, teclado, ratón, sonido y música |
| Escena | `hd_scene.c`, `hd_fx.c`, `hd_actors.c` | Convierte cada instante del juego en geometría, luces, chispas y modelos |
| Dibujo | `mac_hd.m`, `mac_models.m`, `hd_shaders.metal` | Lo pinta con la gráfica |
| Vega: cuerpo | `comp.c`, `comp_nav.c` | Se mueve, dispara, ayuda y busca caminos |
| Vega: voz | `mac_voz.m` | Oye, entiende, piensa y habla |

## Del mapa de 1997 a la imagen

DOOM guarda sus mapas en dos dimensiones, con alturas. `hd_scene.c` los convierte en paredes, suelos y techos en 3D al entrar en cada nivel, y los actualiza cuando algo se mueve.

```mermaid
flowchart TD
    A[Mapa y objetos del juego] --> B[Geometría, modelos y luces]
    B --> C[Primera pasada:<br>color, relieve, brillo y distancia]
    B --> S[Sombras del sol y de cada luz]
    C --> D[Iluminación]
    S --> D
    D --> E[Reflejos y niebla]
    E --> F[Suavizado entre cuadros]
    F --> G[Resplandor, color y marcador]
```

- **Materiales.** Cada textura original se reconoce como metal, piedra, madera o tierra, y se combina con una fotografía de ese material. Así conserva su dibujo y gana detalle.
- **Resolución.** Si un cuadro tarda demasiado, baja un poco la resolución interna; si sobra tiempo, la sube.
- **Texturas.** `herramientas/comprimir.m` las convierte a BC7 y BC5, que la gráfica lee sin descomprimir. Pasaron de 612 a 114 MB.

![Memoria del juego](img/memoria.svg)

## Modelos

Las criaturas y las armas vienen de Unvanquished y Xonotic, convertidas con `herramientas/iqe2mdl.c`. Los objetos, los árboles, las antorchas, el cacodemon, el elemental del dolor y el alma perdida no son descargas: los genera `herramientas/objetos.swift` con código.

El juego original solo dice «este enemigo está en su dibujo número 7». `hd_actors.c` lo traduce a una animación continua y mezcla una con otra para que no haya saltos.

## Vega

### Oír

El reconocimiento de voz de Apple trabaja dentro del Mac. La cancelación de eco quita el sonido del juego y la voz de Vega, y además se comparan las palabras para descartar las que acaba de decir ella. Por eso puedes interrumpirla.

### Entender

1. **Palabras clave**, para las órdenes claras.
2. **Significado.** Si no hay ninguna, la frase se compara con ejemplos de cada orden. «Ando bien golpeado» se parece a pedir un botiquín.
3. **Conversación.** Lo demás es charla.

La orden se cumple al momento, sin esperar al modelo de lenguaje.

### Pensar

El modelo recibe una nota con lo que pasa de verdad (salud, munición, enemigos a la vista y lo que Vega acaba de hacer) y tu frase. La conversación solo crece por el final: así el modelo lee únicamente lo nuevo y empieza a hablar en uno o dos segundos.

```mermaid
sequenceDiagram
    actor Tú
    participant Oído
    participant Vega
    participant Modelo
    Tú->>Oído: «Dame un arma mejor»
    Oído->>Vega: orden ARMA
    Vega->>Vega: te lanza una escopeta
    Vega->>Modelo: situación + lo que hizo + tu frase
    Modelo-->>Vega: respuesta, frase a frase
    Vega-->>Tú: la dice en voz alta
```

El modelo tarda en cargar. Hasta que está listo, Vega obedece y contesta con frases preparadas; si le hiciste una pregunta, la responde al despertar.

![Tiempo hasta que Vega conversa](img/despertar.svg)

### Encontrar el camino

`comp_nav.c` calcula rutas sobre el mapa y tiene en cuenta puertas, llaves, ascensores e interruptores. Si se atasca, prueba otra ruta.

## Pruebas

```bash
make -C src doom-test                      # versión que vigila los errores de memoria
mkdir -p wads                              # con freedoom1.wad y freedoom2.wad dentro
herramientas/probar-mapas.sh resultados    # un jugador automático recorre los 68 mapas
```

La versión actual pasa los 68 sin errores. `doom-hdbench` dibuja sin ventana, para medir tiempos y sacar capturas como las de la portada.
