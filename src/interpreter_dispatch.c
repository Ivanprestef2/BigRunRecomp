/* BigRunRecomp: distribución SIN código del juego (interpreter-only).
 *
 * Tablas de despacho vacías a propósito: ningún código generado desde la
 * ROM entra en este binario, así que el ZIP se puede repartir tal cual y
 * el launcher pide la copia legal del usuario. Todo el código guest lo
 * ejecuta el tier intérprete (LLE) del framework, igual que en la Fase 1
 * (100 % interpretado, 0 despachos nativos, 0 misses).
 *
 * No es un stub: no se inventa ningún resultado guest; el intérprete
 * ejecuta las instrucciones reales de la ROM que aporta el usuario.
 * La variante AOT (COMPILAR-TODO.sh linux/windows/android) sigue siendo
 * la rápida; esta es la repartible.
 */
#include "cpu_state.h"
#include "program_module.h"

#if !defined(BIGRUN_INTERPRETER_ONLY)
#error "interpreter_dispatch.c solo se compila con BIGRUN_INTERPRETER_ONLY"
#endif

const DispatchEntry g_dispatch_table[] = {
    { 0xFFFFFFFFu, { NULL, NULL, NULL, NULL }, 0 },
};
const unsigned g_dispatch_table_count = 0u;

const AotResumeEntry g_aot_resume_table[] = {
    { 0xFFFFFFFFu, 0, NULL },
};
const unsigned g_aot_resume_count = 0u;

const RamRoutineGuard g_ram_routine_guards[] = {
    { 0xFFFFFFFFu, 0u, 0u },
};
const unsigned g_ram_routine_guard_count =
    (unsigned)(sizeof(g_ram_routine_guards) / sizeof(g_ram_routine_guards[0]));

static SnesProgramModule g_program_module;

SNES_PROGRAM_MODULE_CONSTRUCTOR(bigrun_interpreter_module_register) {
  g_program_module.id = "main";
  g_program_module.symbol_prefix = "";
  g_program_module.program_digest = "";
  g_program_module.build_digest = "";
  g_program_module.dispatch = g_dispatch_table;
  g_program_module.dispatch_count = g_dispatch_table_count;
  g_program_module.guards = g_ram_routine_guards;
  g_program_module.guard_count = g_ram_routine_guard_count;
  g_program_module.resumes = g_aot_resume_table;
  g_program_module.resume_count = g_aot_resume_count;
  /* rom_size/rom_sha256 quedan a cero: este módulo no se generó desde
   * ninguna imagen; la identidad la verifica el launcher contra
   * rom_identity.txt antes de arrancar. */
  snes_program_module_register(&g_program_module);
}
