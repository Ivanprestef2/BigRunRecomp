#!/usr/bin/env python3
"""Migra arboles con la version Android-only del parche resume-audio.

La primera version de patches/snesrecomp-android-resume-audio-clock.patch
envolvia los bloques en #if defined(__ANDROID__). Al extenderlo a PC
(Linux/Windows), un arbol que ya tenia esa version aplicada no acepta
el parche nuevo ni en apply ni en reverse-check. Este script quita
solo esos dos guards (contexto exacto) para que el parche nuevo quede
reconocido como ya aplicado. Idempotente: sin guards, no toca nada.
"""
import pathlib
import sys

path = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else
                    "snesrecomp/runner/src/desktop/host_main.c")
if not path.exists():
    sys.exit(0)
s = path.read_text()
orig = s
s = s.replace(
    "#if defined(__ANDROID__)\n"
    "    if (queued > HOST_AUDIO_HIGH_WATER * 2u) {\n"
    "      /* BigRunRecomp: en pantallas de carga/mapa el guest corre por\n"
    "       * encima de tiempo real y llena la cola; esperar al consumidor\n"
    "       * aqui frenaba el guest despues de la carga y los bajones se\n"
    "       * repetian. Backlog >256 ms = audio viejo: se descarta y la\n"
    "       * entrega rearranca con su colchon, sin tocar el ritmo guest. */",
    "    if (queued > HOST_AUDIO_HIGH_WATER * 2u) {\n"
    "      /* BigRunRecomp (Android y PC): en pantallas de carga/mapa el\n"
    "       * guest corre por encima de tiempo real y llena la cola;\n"
    "       * esperar al consumidor aqui frenaba el guest despues de la\n"
    "       * carga y los bajones se repetian (en PC poco potentes igual).\n"
    "       * Backlog >256 ms = audio viejo: se descarta y la entrega\n"
    "       * rearranca con su colchon, sin tocar el ritmo guest. */")
s = s.replace(
    "      return;\n    }\n#endif\n"
    "    /* Callbacks may run without consuming native PCM",
    "      return;\n    }\n"
    "    /* Callbacks may run without consuming native PCM")
s = s.replace(
    "      SetAudioPaused(audiopaused);\n"
    "#if defined(__ANDROID__)\n"
    "      if (!audiopaused) {\n"
    "        /* BigRunRecomp: al reanudar tras pausa, la cola de audio quedaba\n"
    "         * llena (~128 ms) y el productor esperaba al consumidor en cada\n"
    "         * frame: bajones tras pausa->continuar con juego/audio lentos.\n"
    "         * Cola y reloj de pacing parten de cero; el ritmo guest no\n"
    "         * cambia, solo se descarta el backlog de la pausa. */",
    "      SetAudioPaused(audiopaused);\n"
    "      if (!audiopaused) {\n"
    "        /* BigRunRecomp (Android y PC): al reanudar tras pausa, la\n"
    "         * cola de audio quedaba llena (~128 ms) y el productor esperaba\n"
    "         * al consumidor en cada frame: bajones tras pausa->continuar\n"
    "         * con juego/audio lentos. Cola y reloj de pacing parten de\n"
    "         * cero; el ritmo guest no cambia, solo se descarta el backlog\n"
    "         * de la pausa. */")
s = s.replace(
    '        SDL_Log("BigRunRecomp perf: evento=pausa");\n      }\n#endif\n    }',
    '        SDL_Log("BigRunRecomp perf: evento=pausa");\n      }\n    }')

# v20: preserve-sfx pasa de Android-only a Android+PC (Ivan: efectos de
# menu tambien faltaban en PC, ej. SELECT STAFF). Arboles con v19
# aplicado: quitar el guard y actualizar el comentario.
s = s.replace(
    "#if defined(__ANDROID__)\n"
    "    /* BigRunRecomp Android: el productor de audio no bloquea al guest\n"
    "     * de forma sostenida (eso era la camara lenta). Pero v18 descartaba\n"
    "     * toda la cola al pasar 256 ms y ahi se perdian efectos cortos de\n"
    "     * menu: antes de llegar a ese punto se da al consumidor una espera\n"
    "     * acotada de 12 ms para drenar, y el descarte queda solo para\n"
    "     * backlog extremo (>512 ms, abajo). */",
    "    /* BigRunRecomp (Android y PC, v20): el productor de audio no\n"
    "     * bloquea al guest de forma sostenida (eso era la camara lenta en\n"
    "     * Android; en PC la espera larga tambien podia frenar el ritmo y\n"
    "     * perder efectos cortos de menu al descartar backlog). Antes del\n"
    "     * descarte se da al consumidor una espera acotada de 12 ms para\n"
    "     * drenar, y el descarte queda solo para backlog extremo\n"
    "     * (>512 ms, abajo). */")
s = s.replace(
    "      continue;\n    }\n#endif\n"
    "    if (queued > HOST_AUDIO_HIGH_WATER * 4u) {",
    "      continue;\n    }\n"
    "    if (queued > HOST_AUDIO_HIGH_WATER * 4u) {")

if s != orig:
    path.write_text(s)
    print(" [OK] Parches audio migrados de Android-only a Android+PC.")
