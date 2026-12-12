# Harvest Moon: Native Edition

[English](README.md) · **Español** · [Português do Brasil](README.pt-BR.md)

**Native Edition es un fork independiente de [HarvestMoonSnesDecomp](https://github.com/RodoLy/HarvestMoonSnesDecomp)**, la reimplementación en C de Harvest Moon para SNES.

> [!IMPORTANT]
> Si encuentras un error en Native Edition, comunícaselo al responsable de este fork. No abras una incidencia en el proyecto original por un fallo de esta edición. Indica la plataforma, la escena y los pasos para reproducirlo.

[![Consíguelo en RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/game/harvestmoonnativeedition)

## 2.3.2

- **Corazones cercanos.** La mejora viene desactivada. Actívala en Mejoras → Calidad de vida para ver el retrato, el nombre y los corazones sobre los personajes cercanos. Con Pretendientes masculinos activado, los cinco hombres usan las mismas tarjetas. Se muestran hasta tres personajes en escritorio y uno en Android.
- **Menú de pausa.** La pestaña Corazones usa los retratos de frente corregidos para los cinco pretendientes masculinos en la versión original 1.5.2.
- **Diálogo inicial y tiendas.** La primera conversación de la granja mantiene su alineación horizontal al abrir la pantalla del nombre. Los controles táctiles muestran un botón en la puerta de una tienda cerrada si hay un aviso que leer. El primer día, el mostrador ofrece las acciones disponibles y también puedes acercarte a los personajes para hablar.
- **RecompLauncher.** Los paquetes de escritorio incluyen el manifiesto junto al ejecutable en la raíz. El manifiesto ofrece los siete idiomas, el idioma del sistema y los tres modos de pantalla. Los píxeles suaves son el ajuste inicial.

## 2.3.1

Usa el botón del globo en la esquina superior derecha del menú Native Edition o de la pantalla de título para cambiar de ROM o de idioma de la interfaz. En la pantalla de selección con el logo Native Edition, pulsa **Seleccionar ROM**. Verás las ediciones compatibles durante cinco segundos y después se abrirá el selector de archivos. Pulsa **OK** para abrirlo de inmediato.

La mochila admite nueve pilas de diez, incluido el forraje. Selecciona una casilla para sacar o enviar sus unidades. Puedes activar la alimentación manual y consultar en Animales quién ha comido hoy. Se admiten las ROM de EE. UU., Europa y Japón, parches de código, la carpeta de partidas de RecompLauncher y copias de los diarios.

## Novedades de Native Edition

En **Opciones → Idioma** puedes elegir inglés, español, italiano, portugués de Brasil, francés, alemán o ruso para los menús, el inventario y las indicaciones. Los diálogos originales usan el idioma de la ROM.

- **Pantalla y cámara.** Elige 4:3, 16:9 o anchura sin límite. El camino de la introducción, el cruce de tres caminos y el mirador de la montaña amplían el paisaje a ambos lados. En el cruce, las salidas llegan al borde visible y el camión conserva su velocidad. Se corrigieron arbustos recortados, vallas, vegetación bajo la lluvia y transiciones. El zoom sigue al personaje al 100, 125, 150 o 200 %. Los diálogos conservan su tamaño y quedan centrados incluso junto al borde.
- **Controles táctiles.** Los botones contextuales muestran acciones como hablar, entregar algo, pescar, leer un diario o entrar y salir de las aguas termales. Al comprar, el signo **$** da paso a **✓** para confirmar. Toca el diálogo mientras aparece para mostrar la página completa. Puedes usar la palanca analógica, la cruceta circular o los botones clásicos. En Android puedes activar **Toca para caminar**. La cruceta reaparece cuando hay que elegir una respuesta.
- **Diseño de los controles.** Arrastra para mover, pellizca para cambiar el tamaño y ajusta la opacidad de cada botón o del conjunto. Puedes ocultar controles y restaurar su disposición. Una acción sigue pulsada hasta levantar el dedo, aunque este salga del botón.
- **Menús y partidas.** El menú inicial conserva las nubes animadas y permite elegir un diario por toque, volver y saltar la demostración. Antes de sobrescribir un diario se pide confirmación. Los estados guardados muestran una captura centrada en el personaje.
- **Indicadores durante el juego.** El retrato muestra la energía en un anillo y abre el inventario. Tocar el reloj activa Select. Los dos espacios de equipo resaltan el objeto activo y desaparecen cuando ambos están vacíos. En Android se cambia de herramienta por toque.

**Corazones cercanos** viene desactivada. Actívala en **Mejoras → Calidad de vida** para ver el retrato, el nombre y los corazones sobre cada personaje cercano con quien puedas casarte. Al activar **Pretendientes masculinos**, los cinco hombres también aparecen. Se muestran hasta tres personajes en escritorio y uno en Android.

| Nina | Transportista |
|---|---|
| ![Retrato, nombre y corazones sobre Nina](docs/screenshots/nearby_hearts.png) | ![Retrato, nombre y corazones sobre el transportista](docs/screenshots/nearby_hearts_suitor.png) |

- **Animales e inventario.** El perro y el caballo adulto rodean obstáculos cuando los llamas. Sus iconos aparecen si los tienes y están en el mismo mapa. En Android puedes silbar tocándolos. El menú **M** incluye ambos animales y permite inspeccionar, seleccionar y arrastrar objetos con ratón o por toque. El cobertizo remoto permite retirar herramientas desde cualquier lugar. La bolsa de cosecha opcional añade nueve casillas.
- **Trucos.** Se corrigió la detención del reloj. Puedes modificar el agua, pienso, corazones, felicidad, envíos y colisiones, además del dinero, la energía y el tiempo atmosférico. Con un diario cargado también puedes equipar herramientas, llenar el cobertizo, mejorar la casa, obtener bayas de poder o cambiar la hora y la fecha al despertar.
- **Valores iniciales.** En escritorio se usa pantalla completa en 16:9. Android empieza sin límite de anchura, con palanca analógica y botones contextuales. La imagen suave, los indicadores y el menú estilo Harvest Moon 64 están activos. El cobertizo remoto, la bolsa de cosecha y caminar por toque son opcionales.

## Sobre la reimplementación original

<!-- progress -->
![Reescrito en C: 100.00%](https://img.shields.io/badge/reescrito%20en%20C-100.00%25-2f855a)

**100.00%** del código del juego reescrito en C y verificado: 45176 de 45176 instrucciones, 778 de 778 rutinas (100.0%).
Se calcula con `python3 tools/progress.py --decomp ../HM-Decomp` sobre el desensamblado de HM-Decomp.
<!-- /progress -->
![plataforma: Windows / macOS / Linux / Android](https://img.shields.io/badge/platform-Windows%20x64%20%7C%20Windows%20ARM64%20%7C%20macOS%20%7C%20Linux%20%7C%20Android-blue)
![ROM: no incluida](https://img.shields.io/badge/ROM-no%20incluida-red)


Todo el juego reescrito, rutina por rutina, en C que una persona puede leer
y modificar, y **jugable solo sobre ese C**. Cada rutina se comprobó contra
la original byte por byte (toda la memoria, los registros del procesador y
los del DMA deben quedar idénticos). En sentido estricto es una
*reimplementación* en C: el juego se escribió en ensamblador 65816, así que
no había C original que recuperar. Parte del desensamblado de la comunidad
[HM-Decomp](https://github.com/ElisaS-Codes/HM-Decomp) (ElisaS-Codes y
DasK) y es proyecto hermano de
[HarvestMoonSNESRecomp](https://github.com/RodriLoy/HarvestMoonSNESRecomp).

## Jugarlo

Descarga una compilación de Native Edition desde las releases de este fork o [compila este fork](#compilar-y-comprobar).

> [!IMPORTANT]
> **Necesitas tu propia copia legal de Harvest Moon (USA o Europa) o de Bokujou Monogatari (Japón).** No se incluye
> la ROM ni nada sacado de ella: la primera vez el programa te pide tu
> copia, la revisa y la recuerda. Por favor no pidas ROMs.

**[⬇ Descargar la v2.3.2](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/tag/v2.3.2)** (todas las versiones: [Releases](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases)) · Novedades: [CHANGELOG.md](CHANGELOG.md)

| | Descarga | O compílalo tú |
|---|---|---|
| **Windows** 10/11 | [**HarvestMoon-2.3.2-Windows.zip**](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Windows.zip): descomprime y abre `HarvestMoonNative.exe` | `build.bat` |
| **Mac** (macOS 11+) | [**HarvestMoon-2.3.2-Mac.zip**](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Mac.zip): descomprime y doble clic en `Harvest Moon.command` | `build_mac.command` |
| **Android** 8+ | [**HarvestMoon-2.3.2-Android.apk**](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Android.apk): ábrelo en el equipo para instalarlo | `build_android.bat` (en Windows) |
| **Linux** (x86_64) | [**HarvestMoon-2.3.2-Linux.tar.gz**](https://github.com/VoidPassenger/HarvestMoonNativeEdition/releases/download/v2.3.2/HarvestMoon-2.3.2-Linux.tar.gz): descomprime y ejecuta `./HarvestMoonNative` | [ver abajo](#compilar-y-comprobar) |

El selector del juego también admite un ZIP con una ROM .sfc o .smc e inicia el juego tras extraerla. Durante la partida, **Opciones → Exportar diarios** guarda ambos diarios del cartucho en un archivo .srm. **Restaurar diarios** importa ese archivo y reinicia el juego. Los estados numerados se guardan por separado.

Android instala el nuevo paquete `io.github.voidpassenger.hmnative` como otra aplicación. Para migrar, copia el .srm anterior antes de desinstalar la aplicación antigua y usa **Restaurar diarios** en la nueva.

**O desde [RecompLauncher](https://recomplauncher.com)** (Windows, Mac,
Linux): instala el juego, te pide tu ROM una vez, la revisa y arranca el
juego directo, con pantalla completa, panorámica y tamaño de ventana en la
página del juego. El archivo que le dice cómo es
[`recomplauncher.json`](recomplauncher.json), en cada descarga (apunta a las versiones de este fork). A mano, el
mismo arranque es `HarvestMoonNative --no-launcher --game "ruta/a/rom.sfc"`.
Solo con control: **L3** (o Guía) abre el menú del juego, y la línea de
abajo dice qué botones de tu control eligen y regresan.

> [!NOTE]
> **La primera vez tu computadora o teléfono te va a advertir: es normal.**
> Los programas no están firmados con un certificado de pago y el APK no
> viene de la Play Store. Windows: **Más información → Ejecutar de todas
> formas**. Mac: clic derecho → **Abrir**. Android: permite instalar apps
> desde tu navegador o explorador. Las descargas las compila GitHub con
> este código público (pestaña **Actions**) y cada versión trae su SHA-256.

**En Android** los controles se dibujan en la pantalla con el aspecto de
los menús del juego (se ocultan cuando usas un mando o los botones del
equipo). En un equipo de dos pantallas como la **AYN Thor**, el menú de
pausa queda en vivo en la pantalla de abajo y se usa tocándolo (abre la
app en la pantalla de arriba).

| Botones clásicos en pantalla ancha | Botones clásicos en 4:3 |
|---|---|
| ![Botones clásicos en pantalla ancha](docs/screenshots/android_classic_wide.jpg) | ![Botones clásicos en 4:3](docs/screenshots/android_classic_4_3.jpg) |

En el modo contextual, los botones aparecen según lo que el personaje puede hacer en ese momento, como usar una herramienta o recoger un animal.

| Pantalla ancha | 4:3 con herramienta | 4:3 con interacción disponible |
|---|---|---|
| <img src="docs/screenshots/android_context_wide.jpg" alt="Pantalla ancha" width="260"> | <img src="docs/screenshots/android_context_tools.jpg" alt="4:3 con herramienta" width="260"> | <img src="docs/screenshots/android_context_dog.jpg" alt="4:3 con interacción disponible" width="260"> |

## Qué trae

Estas funciones del proyecto original también están disponibles en Native Edition.

### Un launcher con el aspecto del juego

La primera pantalla del programa, dibujada a la resolución del SNES con los
marcos de madera del juego; en el juego se abre con **Esc** (o L3 / Guía) y
el juego queda en pausa. El idioma se elige en Opciones.

- **Opciones**: pantalla completa, tamaño de ventana, píxeles nítidos o
  exactos, vsync, pantalla ancha, sprites sin parpadeo, volumen, velocidad
  del avance rápido, idioma.
- **Controles**: **los mandos se configuran solos** (Xbox, PlayStation,
  Switch Pro, 8BitDo… por USB o Bluetooth): conectas uno y juegas. Igual
  puedes cambiar cada botón y cada tecla.
- **Estados guardados**: 10 espacios (F1–F10 cargar, Shift+F1–F10 guardar).

| Menú inicial | Ajustes en la pantalla de título | Opciones |
|---|---|---|
| ![Menú inicial](docs/screenshots/launcher.png) | ![Ajustes en la pantalla de título](docs/screenshots/title_options.png) | ![Opciones](docs/screenshots/options.png) |

| Teclado | Mando |
|---|---|
| ![Teclado](docs/screenshots/controls.png) | ![Mando](docs/screenshots/gamepad.png) |

### Pantalla ancha

Más mapa a los lados en vez de franjas negras, tan ancho como tu pantalla
(16:9 o 16:10), también en las pantallas de inicio.

| Original (4:3) | Pantalla ancha |
|---|---|
| ![4:3](docs/screenshots/widescreen_off.png) | ![16:9](docs/screenshots/widescreen.png) |

### Menú de pausa estilo Harvest Moon 64 *(M o R3)*

Fecha, dinero y energía; tus herramientas y la bodega; los corazones de
cada chica; el estado de la granja; y cada vaca y gallina con su propio
sprite, corazones y cuidados del día. Todas las imágenes son las del
juego, leídas de tu ROM.

| Inventario | Corazones | Granja | Animales |
|---|---|---|---|
| ![Inventario](docs/screenshots/pause_tools.png) | ![Corazones](docs/screenshots/pause_hearts.png) | ![Granja](docs/screenshots/pause_farm.png) | ![Animales](docs/screenshots/pause_animals.png) |

### Nuevo: pretendientes hombres

Cinco hombres se pueden enamorar como las chicas (una mejora, apagada de
fábrica): **el fan de Eve**, **un carpintero**, **el papá de Ann** y **los
dos trabajadores de envíos**. Cada uno tiene sus regalos favoritos, frases
en la caja de texto del juego, corazones en el menú de pausa, un **evento de
corazón** a los cinco corazones, baile en los festivales de las Flores y de
la Cosecha y su propia frase en la Noche de las Estrellas. Con diez
corazones, la Blue Feather lleva a **la boda** (la escena del propio juego);
ya casados, él vive el día de la esposa en la casa y en la granja, y con
"Tu esposa te ayuda" hace sus quehaceres. Los hijos llegan por **adopción**:
dos Duendes de la Cosecha traen al bebé a la cuna. También está en **el
final**. Todo se guarda en el diario ([detalles](CHANGELOG.md),
[el plan](docs/suitors/PLAN.es.md)).

| La boda | En casa |
|---|---|
| ![La boda](docs/screenshots/suitors_wedding.png) | ![En casa](docs/screenshots/suitors_home.png) |

### Nuevo: la Diosa de la Primavera

Las ofrendas en su estanque de la montaña le suben los corazones (una
mejora, apagada de fábrica). Con diez corazones, una **Golden Feather**
mostrada en su estanque la hace salir del agua; una semana después **la
boda** es frente a la iglesia, con los siete Duendes de la Cosecha de
invitados. Ya casados, ella flota por el día de la esposa, bendice el campo
a mediodía, conversa contigo, puede tener **hijos** y camina contigo en
**el final**. Su cara y sus corazones están en el menú de pausa
([detalles](CHANGELOG.md)).

| Sus corazones | La boda | En casa | Conversando | Un hijo | El final |
|---|---|---|---|---|---|
| ![Corazones](docs/screenshots/goddess_hearts.png) | ![Boda](docs/screenshots/goddess_wedding.png) | ![Casa](docs/screenshots/goddess_home.png) | ![Conversando](docs/screenshots/goddess_talk.png) | ![Hijo](docs/screenshots/goddess_child.png) | ![Final](docs/screenshots/goddess_ending.png) |

### Más mejoras

- **Mochila de cosechas** (con el menú de pausa): Q guarda lo que cargas,
  también el forraje del silo: 9 casillas de hasta 10 de una misma cosa, y
  saca de la casilla que marques en el menú de pausa; mantenida en la caja
  de envíos, envía esa casilla entera.
- **Comida a mano**: en el establo, A con forraje en las manos frente a una
  vaca adulta, y lo come de tu mano (alimentada ese día, sin llenar su comedero).
- **Tu esposa te ayuda**: casado y con sus diez corazones, te ofrece ayuda
  por un día, tres o una semana; en las mañanas alimenta a los animales y
  riega (la mitad del trabajo como máximo, cada planta lo mismo que tú).
- **Su ropa de soltera algunos días**: uno de cada dos días se viste con la
  ropa de antes de la boda.
- **Caminar entre cultivos** (se mecen al pasar) y **una semilla a la vez**.
- **Controles con ratón**: clic para usar una herramienta, caminar o hablar.
- **Juego sin fin**, **texto rápido**, **días más largos**, **avance rápido** (Tab) y **trucos**.

*(Las capturas muestran los menús en inglés; el idioma se cambia en Options → Language.)*

### Mods de la comunidad

En **Mejoras → Mods** puedes activar **La Diosa de la Primavera** y **Pretendientes hombres** por separado. Ambos vienen desactivados.

Nuevas imágenes, textos, mapas o música como parches IPS / BPS, en una
carpeta dentro de `mods/`; la página **Mods** del launcher activa o apaga
cada uno. Tu ROM nunca se modifica. Cómo hacer uno:
[docs/MODS.es.md](docs/MODS.es.md).

### Teclas

| Tecla | SNES / acción |
|---|---|
| Flechas · X Z S A · C V | Cruceta · A B X Y · L R |
| Enter · Shift derecho | Start · Select |
| Esc · M · Tab (mantenida) | Launcher · menú de pausa · avance rápido |
| F1…F10 · Shift+F1…F10 · F11 | Cargar · guardar un estado · pantalla completa |

## El código

Las 778 rutinas del juego están en `src/`, un archivo por sistema (el
clima, la granja, los animales, los eventos, los menús…), con nombres que
se leen: `src/hm_vars.h` nombra una sola vez cada variable que comparten
los archivos, con una nota de para qué sirve, y `src/hm_regs.h` los
registros de la consola. **[GUIDE.es.md](GUIDE.es.md)** explica cómo
funciona el juego por dentro, para quien no sabe nada de esto, con todo lo
descubierto en el camino (las probabilidades del clima, los errores del
juego original…). En inglés: [GUIDE.md](GUIDE.md).

- `src/` — las rutinas, y el comprobador que las compara con las
  originales (`hm_decomp.c`).
- `native/` — la versión jugable: la ventana, el sonido y los controles
  (`main.c`), el launcher, las mejoras, y los chips de imagen y sonido de
  la consola (`native/chips/`, de snesrecomp, sin cambios).
- `tools/`, `scripts/` — las pruebas y sus recorridos.
- `DECOMPILATION.md` (el método) y `STATUS.md` (notas).

### Compilar y comprobar

```
cmake -S native -B build/native && cmake --build build/native
build/native/HarvestMoonNative /ruta/a/tu/rom.sfc
```

Para Windows desde Linux agrega `-DCMAKE_TOOLCHAIN_FILE=native/mingw-w64.cmake`.
Para comparar las rutinas con las originales, con
[HarvestMoonSNESRecomp](https://github.com/RodriLoy/HarvestMoonSNESRecomp)
y HM-Decomp junto a esta carpeta:

```
tools/build.sh --rom /ruta/a/tu/rom.sfc
HM_ROM=/ruta/a/tu/rom.sfc tools/check.sh 2000 10
```

## Por qué existe el proyecto original

Así describe su motivación el autor del proyecto original.

Harvest Moon es uno de mis juegos favoritos. Después de la recompilación
quise ir más lejos: entender el juego rutina por rutina y que se jugara
solo sobre ese código.

**Este proyecto se hizo con ayuda de IA.** Yo lo dirigí y supervisé cada
paso: qué hacer, cómo debía comportarse, probarlo en mi propia PC y decidir
qué se queda. Si no te gusta que se haya hecho con ayuda de IA, está bien:
simplemente no lo uses.

## Aviso legal

Este repositorio y sus versiones **no contienen la ROM ni nada generado a
partir de ella** (ni código, gráficos, textos o música del juego): los
programas leen tu copia al iniciar. Necesitas tu propia copia legal de
*Harvest Moon (USA)*, SHA-256
`73a3aa87ddd5ce5df5ba51292316f42b6e128280179b0a1b11b4dcddc17d4163`, de
*Harvest Moon (Europe)*, SHA-256
`8132c05907286564bff12906df6f30c2dc6166c7e3f2a6dcafadef8aa29106df`, o de
*Bokujou Monogatari (Japan)*, SHA-256
`c6f59a195737ff5c5eaa15a9f38e8ec38dcb9f6b62a649a93ac4e0d14ba90392`
(ver [docs/versiones/MAPA.es.md](docs/versiones/MAPA.es.md)).

## Licencia

[PolyForm Noncommercial 1.0.0](LICENSE), la misma que HarvestMoonSNESRecomp:
libre para uso no comercial. Cubre solo el código de este repositorio, no
el juego ni sus datos.

## Créditos

- [HM-Decomp](https://github.com/ElisaS-Codes/HM-Decomp) de ElisaS-Codes y
  DasK: el desensamblado, los nombres y el mapa de la RAM.
- [snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp)
  (RetroPortingToolKit / Matthew Stanley): el recompilador sobre el que
  corre el comprobador, y los chips de imagen y sonido (`native/chips/`,
  con sus licencias).
- [HarvestMoonSNESRecomp](https://github.com/RodriLoy/HarvestMoonSNESRecomp):
  las mejoras, el menú de pausa y el mapa de la RAM `hm_ram.h`.
- [SDL3](https://libsdl.org): ventana, sonido y mandos.
- [Recomp Achievements](https://github.com/elripalda/RecompAchievements)
  (RecompLauncher, con rcheevos y cJSON, MIT): los logros
  (`third_party/rl_achievements/`, con su licencia).
- [Pixelify Sans](https://github.com/eifetx/Pixelify-Sans) y
  [Tiny5](https://github.com/Gissio/font_tiny5) (SIL OFL): la letra de los
  menús. Los íconos y la granja del launcher se dibujaron para este proyecto.
- **Harvest Moon** © 1996 Pack-In-Video / AMCCUS, © 1997 Natsume. Todos los
  nombres, personajes y gráficos son de sus dueños; este es un proyecto de
  fans sin fines de lucro, sin relación ni aval de ellos.
