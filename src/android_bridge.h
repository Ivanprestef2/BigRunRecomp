#ifndef BIGRUN_ANDROID_BRIDGE_H
#define BIGRUN_ANDROID_BRIDGE_H
/* Puente Android del título: selector SAF de ROM, log a logcat/archivo
 * y diálogo de error visible. Solo se compila en Android; en escritorio
 * estas funciones no existen y main.c no las llama. */
#ifdef __ANDROID__
/* Registra el selector de documentos en recomp-ui y abre el log.
 * Llamar antes de snesrecomp_desktop_main(). */
void BigRunAndroidInit(void);
/* Si el host devuelve error, deja constancia en logcat + bigrun.log y
 * muestra un diálogo con el motivo en vez de cerrar en negro. */
void BigRunAndroidReportFatal(int rc);
/* Immersive real: oculta/muestra barras de sistema y navegacion y
 * deja dibujar en el notch. Persistido en SharedPreferences por Java;
 * se aplica en launcher y juego y en AMBOS sentidos (toggle). */
void BigRunAndroidSetImmersive(int on);
int BigRunAndroidGetImmersive(void); /* 1/0, -1 sin respuesta */
/* Copia bigrun-perf.log a Descargas (MediaStore) sin PC/adb. */
int BigRunAndroidExportPerfLog(const char *src_path);
#endif
#endif
