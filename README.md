<div align="center">

# DOOM 2026 para Mac

**El código original de DOOM (1997), llevado a macOS con un motor gráfico nuevo<br>y una compañera con la que hablas de viva voz.**

![macOS 14+](https://img.shields.io/badge/macOS-14%2B-black?logo=apple)
![Apple Silicon](https://img.shields.io/badge/probado%20en-M2-555)
![Metal](https://img.shields.io/badge/gr%C3%A1ficos-Metal-8a8f98)
![C y Objective-C](https://img.shields.io/badge/c%C3%B3digo-C%20%2B%20Objective--C-3b6ea5)
![GPL v2](https://img.shields.io/badge/licencia-GPL%20v2-3fb68b)

![Un templo iluminado por antorchas](docs/img/templo.jpg)

</div>

## El mismo sitio, 29 años después

| 1997 | Ahora |
|:---:|:---:|
| ![La primera sala con los gráficos originales](docs/img/clasico.jpg) | ![La misma sala con el motor nuevo](docs/img/base.jpg) |

Es el mismo mapa y la misma lógica de juego. Cambia todo lo que se ve. Los gráficos originales siguen ahí con `-clasico`.

## Qué tiene

- **Motor gráfico nuevo en Metal.** Luces con sombra, reflejos, niebla con volumen, materiales fotografiados y resolución que se ajusta sola para mantener la fluidez.
- **Enemigos, armas y objetos en 3D**, con animaciones. Solo siguen planos los cuerpos colgados, los charcos de sangre y algún adorno.
- **Vega, tu compañera.** Pelea a tu lado, te oye por el micrófono, te contesta con voz, te da armas o botiquines y te guía a la salida.
- **Todo en tu Mac.** La voz y la inteligencia funcionan sin enviar nada a internet.
- **Listo para jugar.** Usa los niveles libres de [Freedoom](https://freedoom.github.io); también acepta tu propio WAD original.

| Criaturas | Voladores | Antorchas |
|:---:|:---:|:---:|
| ![Mantis, soldado y araña](docs/img/criaturas.jpg) | ![Alma perdida, cacodemon y elemental](docs/img/voladores.jpg) | ![Antorchas de tres colores](docs/img/antorchas.jpg) |

## Instalar

Necesitas macOS 14 o posterior y las herramientas de Apple (`xcode-select --install`).

```bash
git clone https://github.com/20263rd039-design/doom-2026.git
cd doom-2026
./instalar.sh
```

El instalador compila el juego, prepara las texturas, descarga Freedoom (24 MB, con comprobación de integridad) y lo deja todo en `~/Games/DOOM`.

Para que Vega converse con libertad, instala [Ollama](https://ollama.com) y ejecuta `./instalar.sh -vega`, que descarga el modelo `qwen3.5:4b` (4 GB). Sin él, Vega sigue peleando y entendiendo órdenes, con respuestas ya preparadas.

## Jugar

```bash
~/Games/DOOM/doom.sh
```

| Orden | Qué hace |
|---|---|
| `doom.sh` | Freedoom: Phase 1, cuatro episodios |
| `doom.sh 2` | Freedoom: Phase 2, 32 niveles |
| `doom.sh /ruta/doom.wad` | Tu propio WAD |
| `doom.sh 1 -ventana` | En ventana |
| `doom.sh 1 -clasico` | Gráficos de 1997 |
| `doom.sh 1 -solo` | Sin Vega |
| `doom.sh 1 -sinmicro` | Con Vega, sin micrófono |

En el juego, **V** apaga o enciende el micrófono y **X** le pide a Vega que espere o que venga.

### Cosas que puedes decirle

> «Dame un arma mejor» · «Necesito un botiquín» · «Abre la puerta» · «¿Para dónde hay que ir?» · «Cúbreme» · «No dispares» · «Espérame aquí» · «¿Cómo estás?»

No hace falta decirlo igual: compara el significado, no las palabras. También puedes interrumpirla mientras habla.

## Cómo funciona

```mermaid
flowchart LR
    M([Tu voz]) --> R[Reconocimiento de voz<br>de Apple, en el Mac]
    R --> I{¿Qué pide?}
    I -->|una orden| J[Lógica de Vega]
    I -->|cualquier frase| L[Modelo de lenguaje<br>local, con Ollama]
    J -->|lo que acaba de hacer| L
    L --> V([Voz de Vega])
    J --> D[Juego de 1997]
    D --> G[Motor gráfico<br>en Metal]
    G --> P([Pantalla])
```

El juego de 1997 sigue decidiendo dónde está todo y qué pasa. Encima hay dos piezas nuevas que lo leen: el motor gráfico, que lo dibuja de otra forma, y Vega, que se mueve y dispara con las mismas reglas que tú.

La explicación completa está en **[Cómo funciona](docs/COMO-FUNCIONA.md)**.

## Rendimiento

![Gráfico: trabajo de la gráfica por cuadro](docs/img/cuadro.svg)
![Gráfico: memoria del juego](docs/img/memoria.svg)
![Gráfico: tiempo hasta que Vega conversa](docs/img/despertar.svg)

Medido en un MacBook Air M2 con 8 GB, el único equipo en el que se ha probado. Con 8 GB, el juego y el modelo de lenguaje llenan casi toda la memoria: conviene cerrar otras aplicaciones.

## Limitaciones

- Vega habla español de México. A veces inventa detalles, como puertas o palancas que no existen.
- El reconocimiento de voz falla con frases cortas o con mucho ruido.
- En las pruebas, Vega encuentra sola la salida en 12 de los 68 niveles; en casi todos los demás avanza una parte.
- No hay partidas en red.

## Licencias

- **Código:** [GPL v2](LICENSE), como el DOOM que publicó id Software.
- **Modelos y texturas:** cada uno conserva la suya (CC BY-SA, CC BY, CC0 y GPL v3). Autores y orígenes en [CREDITOS.txt](src/modelos/CREDITOS.txt).
- **Niveles, música y sonidos:** Freedoom, licencia BSD. Se descargan aparte.

Proyecto de aficionado, sin relación con id Software, Bethesda ni ZeniMax. DOOM es una marca de sus propietarios. Este repositorio no contiene datos del juego comercial.

Hecho con ayuda de [Claude Code](https://claude.com/claude-code).
