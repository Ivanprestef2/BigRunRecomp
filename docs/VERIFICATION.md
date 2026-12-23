# Verificación

La regla del proyecto: **todas las funciones asignadas o explicadas**. Si una
función alcanzable no está recompilada ni cubierta por el nivel intérprete, el
resultado típico es pantalla negra o cierre; eso bloquea la fase.

## Cobertura de funciones

- [x] Puntos de entrada registrados: RESET `$8000`, NMI `$B032`, IRQ `$B046`
  (semilla LLE-first en `recomp/symbols.toml`: RESET y NMI en intérprete).
- [~] Inventario inicial (2026-12-18): generación con 4 raíces y 8 variantes
  exactas; captura de cobertura de 3660 frames con 253 tuplas de
  transferencia candidatas a análisis/promoción. Falta promover y barrer
  el juego completo.
- [ ] Saltos indirectos y tablas de despacho resueltos o con respaldo seguro.
- [~] Misses en la primera corrida: 0 dispatch misses y 0 cierres en 960 y
  3660 frames; ejecución S-CPU 100 % interpretada por diseño LLE-first.
  Pendiente el barrido completo.
- [ ] Código alcanzado solo en situaciones raras (averías, fin de etapa,
      game over, final) ejercitado a propósito, no solo el camino feliz.

## Barrido funcional

- [x] Arranque e intro verificados con captura (frames 60–900) y carrera
  en marcha con HUD completo (frames 2400–3600).
- [~] Menús: patrocinador, contratación de equipo y condición/tienda
  verificados con captura; faltan opciones y compras.
- [ ] Las nueve etapas, con paradas, reparaciones y cambios de pieza.
- [ ] Pausa, abandono, game over, continue y final del rally.
- [ ] Sin pantallas negras, sin cierres, sin audio colgado.

## Comparación con referencia

- [ ] Capturas de la build nativa junto a bsnes/Snes9x en las mismas escenas.
- [ ] Menús, HUD y carretera sin recortes en formato original.
- [ ] Audio comparado (música y efectos, sin crujidos ni desfase).

## Empaquetado

- [ ] Inspección de ZIP/APK/tar: sin ROM, sin código generado, sin saves,
      sin claves de firma.
- [ ] SHA-256 de cada artefacto publicado.
- [ ] Lista completa de cambios con capturas en cada release.

## Rendimiento global y cobertura AOT (2026-12-22)

Reporte de Ivan: bajones en casi todo el juego con build AOT opción 1.
Auditoría (ruta drive3, 12.060 frames, VM Xvfb software GL):

- Flags correctos: Release + perfil release = -O3. Rewind y run-ahead
  apagados por defecto. Pseudo-hi-res solo 142 composiciones de 12.060
  (solo noche/mapa). Pacing/vsync del host sin doble espera con
  refresco distinto de 60 Hz (los 120 fps en cargas son presentación
  sin trabajo guest que la limite, no el ritmo del juego).
- Cobertura AOT: el perfil era solo Fase 1. Capturas nuevas de
  conducción larga (drive3 24.060 frames) y menús (sweep 18.060)
  promovieron de 131 raíces/210 variantes/204 AOT/6 LLE a
  **143 raíces/222 variantes/215 AOT/7 LLE**, sin encoger (fase1 como
  perfil histórico). Perfiles en `recomp/profiles/ruta-*.json`.
- Honesto: el % nativo S-CPU en la ruta apenas se mueve (6,44% ->
  6,46%, 0 misses): el grueso interpretado no son funciones sin
  traducir, es el bucle de espera de VBlank (LDA $4210/BPL, ~40 M
  iteraciones en la captura) al que el deadline devuelve al
  intérprete, más el SPC700 interpretado. Quedan interpretados:
  7 variantes LLE-only del análisis, RESET/NMI (force_lle), rutas no
  ejercitadas (final/créditos sin confirmar: la SS1 se cerró con
  TIME OVER) y todo lo que el análisis marca inseguro.
- Optimizaciones seguras del título: sin sondeo táctil SDL por frame
  en PC sin menú (asignaba/liberaba dispositivos cada frame), cursor
  no cada frame, blend del overlay en enteros. Misma ruta sin pacing:
  135,4 -> 144,5 fps equivalentes (+6,7%), CPU 122,3 -> 115,9 s,
  contadores guest idénticos (sin regresión lógica), unit tests OK.
- Pendiente de hardware: si en el PC de Ivan sigue bajando, el
  siguiente sospechoso es presentador/vsync de su pantalla; pedir
  refresco del monitor y si baja a ~30 o a valores intermedios.

## Cobertura exhaustiva + Android oscilante (2026-12-22, versionCode 14)

Ivan: Linux potente 60 Hz con mini caidas; Android baja a ~15 fps,
sube y baja. Pidio traducir todo lo que falta (menus incluidos).

- Barrido nuevo capturado del build de 143 raices, 0 misses en todo:
  attract 30.060 frames, menus alternativos (sponsor/staff/tienda con
  elecciones y botones variados) 36.060, conduccion variada
  (L/R/X/Y/freno/marchas/SELECT/START) 36.060, choques sostenidos
  30.060 y ruta larga drive5 a GOAL/TIME OVER + attract 84.060.
  Perfiles `recomp/profiles/ruta2-*.json[.l]`; fase1/ruta-* historicos.
- 43 landings goto observados declarados como fronteras de funcion en
  `recomp/symbols.toml` (sin eso el analizador no puede promoverlos).
- Regeneracion: **143 raices/222 variantes/215 AOT/7 LLE ->
  254 raices/348 variantes/332 AOT/16 LLE**, sin encoger.
- Replay drive3 12.060: contadores guest identicos al build anterior
  (527.672 despachos, 0 misses; esa ruta no ejercita lo nuevo).
  Replay attract 18.060: ciclos nativos +~11% prorrateado, 0 misses,
  142,6 fps equivalentes VM.
- Honesto: el % nativo S-CPU sigue bajo (drive3 6,46%) porque el
  grueso interpretado es espera de VBlank + SPC700 interpretado
  (99,6 M instrucciones en drive3), no funciones sin traducir.
  Quedan interpretados: 16 variantes LLE-only (inseguras segun
  analisis), RESET/NMI force_lle y rutas no alcanzadas: final/
  creditos sin confirmar (SS1 cierra TIME OVER), etapas 2-9 y
  reparaciones/compras profundas no ejercitadas por script.
- Android: overlay con blend entero precalculado por forma (botones
  ~1,75x en microbench, mismo resultado), barras/caja FPS con
  blend_rect y bandas laterales con plantilla memcpy. Presentador
  GLES2 con textura streaming ya correcto; immersive/autoguardado
  sin coste por frame. La oscilacion a 15 fps en el telefono no es
  reproducible en VM: sospechosos restantes = termica del telefono
  y, sobre todo, si Ivan prueba el APK sin-codigo (interprete) en
  vez del AOT compilado con el sh opcion 1. Android rapido = AOT.

## 2026-12-22 (noche): juego completo, VBlank, SPC700, LLE
- Corrida scriptada SS1-SS9 + final (240000 frames, 10.781.406
  despachos, 0 misses): las 9 etapas, mapas, CLEAR, atardecer SS5,
  amanecer SS6, playa SS9, repaso de mapas y pantalla «Fin.»
  confirmados con captura. Inputs reales de conducción/menús +
  pokes guest documentados solo para cobertura (timer 0x23f0,
  piezas 0x0340-47, distancia 0x1238): no es partida sin asistencia.
  Perfiles ruta3-completo/shop/carry/repair en recomp/profiles/;
  ruta2 quedan históricos (capturas de builds distintos no se
  mezclan como activas). Regenerado: 265 raíces / 359 variantes /
  343 AOT / 16 LLE (antes 254/348/332/16), sin encoger.
- Variantes LLE-only (16): 9 con brk_at_*+structural_poison
  (tablas de datos decodificadas como código: promoverlas sería
  inseguro) y 7 con truncated_call_continuation/
  unproven_callee_exit (salida de callee no probada). Ninguna
  promovida sin evidencia; quedan interpretadas con fallback
  exacto, 0 misses. RESET/NMI force_lle por diseño.
- Espera VBlank: parche patches/snesrecomp-rdnmi-wait-replay.patch
  reproduce el bucle LDA $4210/BPL con costes exactos por paso
  (kill-switch SNESRECOMP_NO_RDNMI_FF=1). SPC700: parche
  snesrecomp-spc700-port-classify-ram-fastpath.patch (clasificación
  de puertos + vía rápida RAM; AOT SPC descartado por código en RAM
  automodificable). Medido misma ruta 7200f: CPU 37,98→29,23 s
  (-23%), WAV idéntico byte a byte, tests framework OK.
  Pendiente: confirmación en hardware de Ivan (Mint/Windows/Android).
