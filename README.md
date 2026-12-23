# BigRunRecomp v0.1.0

![Icono de BigRunRecomp](assets/icon/bigrun-icon-256.png)

Puerto nativo (recompilación estática) de **Jaleco Rally Big Run – The
Supreme 4WD Challenge – 13e Rallye** (Super Famicom, Japón, 1991) para
Android, Windows y Linux, mantenido por @Ivanprestef2.

> **Este repositorio NO contiene el juego.** No hay ROM, guardados ni
> código generado a partir de la ROM. Para compilar y jugar necesitas tu
> propia copia legal del cartucho japonés indicado abajo; el launcher la
> importa/selecciona y verifica su hash. Sin tu copia, esto no arranca el
> juego.

#### Qué es

El código del cartucho se recompila localmente a código nativo con
[SNESRecomp](https://github.com/RetroPortingToolKit/snesrecomp) y el
launcher [recomp-ui](https://github.com/mstan/recomp-ui), sobre SDL3. No es
un emulador empaquetado ni una ROM modificada: el binario final se genera en
tu máquina a partir de tu copia y nunca se distribuye código derivado de
ella desde este repo.

El alcance es fiel al juego original: launcher para tu copia, controles
táctiles movibles en Android, monitor de FPS y menú en juego por secciones.
Sin aumento de resolución interna ni widescreen, por decisión del proyecto,
para no romper el juego.

Copia soportada (única verificada):

| Dato | Valor |
| --- | --- |
| Juego | Jaleco Rally Big Run – The Supreme 4WD Challenge – 13e Rallye |
| Región / revisión | Japón, título interno `BIG RUN`, versión interna 0 |
| Mapeo | LoROM, sin chip especial |
| Tamaño | 1 MiB (1.048.576 bytes, sin cabecera de copiadora) |
| SRAM | No tiene |
| CRC32 | `c157978c` |
| SHA-256 | `44e1b0434c9ceed6d94f26518955597a3ad91d02d8f4270795360eb80a7f0023` |

Otras revisiones/regiones no están verificadas y el script/launcher las
rechazan por hash hasta identificarlas y añadirlas explícitamente.

#### Características (v0.1.0)

- **Juego completo recorrible**: menús de patrocinador, equipo
  (SELECT STAFF), condición/tienda/carga/reparación y las nueve etapas
  SS1–SS9 hasta la pantalla «Fin.», verificados en host con captura. La
  cobertura AOT final es de 265 raíces / 343 variantes AOT; 16 variantes
  marcadas inseguras por el análisis quedan interpretadas con respaldo
  exacto. En la corrida completa de cobertura: 240.000 frames,
  10.781.406 despachos nativos y 0 dispatch misses. Esa corrida combinó
  inputs reales con pokes guest documentados solo para cobertura; no se
  presenta como partida sin asistencia.
- **Launcher recomp-ui**: selección/importación de tu copia con verificación
  por hash, ajustes de pantalla/audio/entrada y configuración de mando.
  En Android usa el selector de archivos del sistema y guarda la copia
  importada en el almacenamiento de la app.
- **Ruta principal de compilación**: fuente + `COMPILAR-TODO.sh`, como en
  VRally3Recomp. Cada quien compila con su copia y obtiene Linux, Windows
  y Android AOT con rendimiento completo.
- **Controles táctiles Android movibles**: juego fiel 4:3 centrado y
  botones en las bandas laterales en pantallas anchas; cruceta, A/B/X/Y,
  L/R, Select/Start, MENU y EDIT se pueden arrastrar a cualquier punto con
  «EDITAR LAYOUT COMPLETO». Tamaño y opacidad ajustables, RESET y layout
  persistente en `touch.ini`.
- **Menú en juego por secciones**: ESC en PC y botón MENU en Android.
  Secciones Juego, Controles, Pantalla, Audio, Guardado y FPS, navegable
  con tacto, ratón, teclado y mando.
- **Estados y autoguardado**: submenú propio de estados con slots 1–4 para
  guardar/cargar, confirmación al sobrescribir o cargar un slot ocupado
  (CANCELAR por defecto) y autoguardado separado al salir, con oferta de
  «seguir donde ibas» al arrancar. El juego no tiene SRAM; los estados son
  la vía de guardado.
- **Monitor de FPS**: activable desde el menú y con F10 en PC. En Android,
  menú FPS → «EXPORTAR LOG RENDIMIENTO» copia el log a Descargas para
  diagnosticar sin PC.
- **Android a pantalla completa immersive**: horizontal forzado, barras del
  sistema ocultas y pantalla completa que entra y sale sin desincronizarse.
- **Icono «BR»** simple, recto y centrado, en Android, Windows y Linux.
- **Rendimiento**: perfil release (-O3) en Linux, Windows y Android.
  Optimizaciones conservadoras de espera de VBlank y SPC700 medidas con
  audio idéntico, y desacople de lógica/audio de la presentación en
  Android para que un frame tardío no ralentice el juego ni el audio.
  Protección de cola de audio para que efectos cortos no se pierdan si se
  acumula backlog; no se inventa sonido donde el juego no lo pone.
- **Sin Save/Mods que confundan**: el juego no tiene SRAM ni mods, así que
  esas opciones no se muestran.

#### Controles

- **Arriba**: marcha baja. **Abajo**: marcha alta.
- **A**: acelerar. **B**: frenar. **Izquierda/Derecha**: dirigir.
- Para salir de la línea de salida: pulsa **Arriba** para meter marcha baja
  y luego mantén **A**.
- **ESC** (PC) / **MENU** (Android): menú en juego. **F10**: monitor FPS.

#### Compilar

Ruta recomendada, probada en Linux Mint: pon tu copia junto a
`COMPILAR-TODO.sh` con el nombre `bigrun.sfc` (o pasa su ruta como segundo
argumento) y ejecuta:

```sh
chmod +x COMPILAR-TODO.sh
./COMPILAR-TODO.sh          # menú; opción 1 = todo
./COMPILAR-TODO.sh todo     # RECOMENDADO: Linux + Windows + Android AOT
./COMPILAR-TODO.sh linux    # solo Linux AOT
./COMPILAR-TODO.sh windows  # solo Windows AOT (cross MinGW)
./COMPILAR-TODO.sh android  # solo Android AOT (APK para tu teléfono)
```

El script verifica el SHA-256 de tu copia, instala solo las herramientas
que falten, descarga las dependencias fijadas por commit, genera el código
recompilado **localmente** desde tu copia, compila y deja los ZIP en
`dist/`, con `compilar.log` y resumen OK/FALLO por plataforma.

> Los ZIP AOT de `dist/` llevan código generado desde tu copia compilado
> dentro del binario: son para tu máquina/teléfono, **no para subirlos a
> GitHub ni repartirlos**. Lo que se publica es este código fuente sin ROM.

Rutas secundarias, para repartir sin código del juego:

```sh
./COMPILAR-TODO.sh dist     # ZIPs sin código Linux/Windows/Android
./COMPILAR-TODO.sh setup    # ZIPs PC: intérprete + fuente, compila al escoger la ROM
```

- **`dist` (sin código)**: binarios interpreter-only, sin ROM y sin código
  generado; el launcher pide la copia legal a cada jugador. Se pueden
  repartir, pero rinden menos que la ruta AOT, sobre todo en Android.
- **`setup` (PC)**: binario intérprete + árbol fuente sin `src/gen`; al
  escoger su copia, cada jugador puede usar **Generate & rebuild** en el
  launcher para compilar el AOT en su propio PC.

Android: `arm64-v8a`, minSdk 28, targetSdk 35. El APK que genera el script
se firma localmente con clave debug para pruebas; para publicar con tu
propia clave, usa tu keystore fuera del repo. **Nunca subas tu keystore ni
tus contraseñas.**

#### Límites honestos

- Solo la copia japonesa indicada arriba. Sin ROM no hay juego.
- Sin aumento de resolución ni widescreen: imagen fiel 4:3, como se decidió
  para no romper el juego.
- 16 variantes inseguras y RESET/NMI quedan interpretados por diseño, con
  respaldo exacto y 0 dispatch misses en las rutas verificadas; el SPC700
  también se interpreta porque su código vive en RAM automodificable.
- La variante sin código es repartible pero más lenta; la ruta recomendada
  para jugar es compilar AOT con tu copia.
- El APK generado por el script va firmado en debug para pruebas; no es una
  firma de publicación.
- Probado por Ivanprestef2 compilando en Linux Mint las tres plataformas,
  con PC perfecto en pantalla de 60 Hz y Android ya sin las bajadas de fps
  tras pausa/mapa. Otros teléfonos y PC menos potentes pueden variar; el
  log de rendimiento exportable ayuda a diagnosticar.

#### Estructura

```text
COMPILAR-TODO.sh   Compilador todo-en-uno (Linux Mint): todo|linux|windows|android|dist|setup
src/               Código host del título: launcher, overlay táctil, menú, estados
recomp/            Configuración de recompilación y perfiles de cobertura (sin datos de la ROM)
patches/           Parches contra SNESRecomp/recomp-ui fijados por commit
android/           Proyecto Android (Gradle, arm64-v8a)
assets/icon/       Icono «BR» y recursos de escritorio
docs/              Builds, verificación, identidad de la copia y notas táctiles
scripts/           Empaquetado de fuente y herramientas de compilación
snesrecomp/        Framework SNESRecomp (submódulo fijado)
recomp-ui/         Launcher recomp-ui (submódulo fijado)
```

`src/gen/` se genera localmente desde tu copia y está ignorado por Git:
nunca se sube.

#### Legal

Jaleco Rally Big Run es propiedad de sus respectivos titulares. Este
proyecto no está afiliado ni respaldado por ellos.

No se distribuye ROM, guardados, assets del juego ni código generado a
partir de la ROM. Debes aportar tu propia copia legal.

El código propio del proyecto se distribuye bajo la licencia de `LICENSE`
(PolyForm Noncommercial 1.0.0). SNESRecomp, recomp-ui y demás dependencias
llevan sus propios términos; revisa sus archivos de licencia y atribución
en cada submódulo. Uso no comercial.

#### Créditos y transparencia

- Mantenimiento y publicación: **Ivanprestef2**.
- Framework: SNESRecomp de RetroPortingToolKit y recomp-ui de mstan y
  contribuidores; SDL3 y demás dependencias según sus licencias.
- **Divulgación de IA:** gran parte del código del título, los parches, la
  cobertura de recompilación y esta documentación fueron desarrollados con
  ayuda de **Muse** (asistente de IA de Meta), bajo dirección y pruebas de
  Ivanprestef2 en su PC y su teléfono. Se declara abiertamente para que
  quien revise el código lo tenga en cuenta.
