# Hoja de ruta

Poco a poco, con una puerta de verificación al final de cada fase. No se pasa
a la siguiente con pantallas negras, cierres o funciones sin asignar sin
explicar.

## Fase 0 — Preparación (completada)

- [x] Identificar la revisión exacta (ver `ROM_IDENTITY.md`).
- [x] Estructura de repositorio lista para GitHub, sin ROM ni derivados.
- [x] Herramienta `tools/probe_rom.py` para verificar copias locales.
- [x] Fijar revisión concreta de SNESRecomp y recomp-ui como submódulos.
  SNESRecomp `72c9356ddf49f457eaab6ec1bfa8cfc4be9e16fb`, recomp-ui
  `78206efd99cda2f9e1345377c4e5421dfdc61906` (ver `framework_pins.txt`).
- [x] Confirmar cadena de compilación de esa revisión: CMake + GCC 13 +
  Rust 1.100 (analizador) + SDL3. En esta VM hace falta
  `-DSDL_X11_XTEST=OFF` al configurar.

## Fase 1 — Boot en escritorio (Linux hecho; Windows pendiente)

- [x] Generar el esqueleto del proyecto con el scaffolder de SNESRecomp
  (2026-12-18, proyecto `BigRunSNESRecomp`, 1 jugador, recomp-ui, sin netplay).
- [x] Primera build nativa Linux x86-64 y arranque verificado headless
  (Xvfb + captura de frames): intro, textos de itinerario y carrera en
  marcha con HUD completo a 133 km/h en el frame 3600.
- [x] Inventario inicial: semilla LLE-first (RESET/NMI en intérprete);
  analizador 4 raíces → 8 variantes exactas, 0 solo-intérprete en la
  generación. Captura de cobertura de 3660 frames: 253 tuplas de
  transferencia observadas, 41.721.864 instrucciones interpretadas,
  0 dispatch misses, 0 cierres.
- [ ] Resolver saltos indirectos y despachos no resueltos uno a uno.

## Fase 2 — Juego completo y correcto (en curso)

- [~] Barrido de menús: patrocinador, equipo y condición/tienda alcanzados
  con captura (barrido de 18.060 frames, 2026-12-18); faltan opciones,
  pausa y compras completas.
- [ ] Las nueve etapas completadas de principio a fin.
- [~] Promoción iteración 1: 131 raíces, 204 variantes AOT; misma ruta de
  3660 frames con 136.218 despachos nativos, 0 misses y frame final
  idéntico byte a byte. CPU nativa 5,37 % en esa ruta y 8,51 % en el
  barrido de 18.060 frames (1.024.783 despachos, 0 misses, 0 cierres).
  Quedan 36 tuplas de transferencia en intérprete por declarar límites
  de función y seguir barriendo etapas.
- [ ] Comparación con capturas y audio contra bsnes/Snes9x de referencia.
- [ ] Sin pantallas negras ni cierres en todo el barrido.

## Fase 3 — Calidad de vida

- [ ] Launcher con importación y verificación por SHA-256.
- [ ] Escalado entero, aspecto correcto, shaders, baja latencia.
- [ ] Save states y guardado persistente de campaña.
- [ ] Traducción ES/EN en runtime.
- [ ] Remapeo, dirección analógica, vibración opcional.

## Fase 4 — Mejoras visuales

- [ ] Estudiar cómo dibuja carretera/fondos (capas, HDMA por scanline).
- [ ] Widescreen adaptativo con menús centrados y HUD reubicado.
- [ ] Parpadeo/límite de sprites, si aparece.
- [ ] Interpolación a 120 Hz experimental, separada de la lógica ~60 Hz.

## Fase 5 — Android

- [ ] Proyecto Android arm64 (JDK 17, SDK/NDK, Gradle).
- [ ] Controles táctiles y mandos Bluetooth/USB.
- [ ] APK firmado verificado: sin ROM, sin saves, sin claves dentro.
- [ ] Prueba en teléfono real.

## Fase 6 — Release

- [ ] Builds verificadas Android, Windows y Linux.
- [ ] Lista completa de cambios y capturas de comprobación.
- [ ] Release en GitHub sin ROM ni código generado.

## Alcance decidido (2026-12-19)

Fiel + launcher + táctil movible + monitor FPS + builds
Linux/Windows/Android. **No** se añaden funciones difíciles o
innecesarias como aumentar resolución interna o widescreen: se
prefiere no romper el juego. Cualquier mejora futura debe pasar la
misma puerta de verificación (sin negros, sin cierres, 0 misses).
