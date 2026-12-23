package org.bigrunrecomp.app;

import android.app.AlertDialog;
import android.content.ComponentName;
import android.content.pm.ActivityInfo;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.content.SharedPreferences;
import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.os.Handler;
import android.os.Looper;
import android.widget.Toast;
import android.provider.OpenableColumns;
import android.content.ContentValues;
import android.provider.MediaStore;
import android.os.Environment;
import java.io.FileInputStream;
import android.util.Log;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

/**
 * Actividad principal de BigRunRecomp.
 *
 * SDL3 va enlazado ESTÁTICAMENTE dentro de libmain.so (no hay
 * libSDL3.so en el APK), por eso getLibraries() carga solo "main".
 *
 * Antes de que SDL arranque el hilo nativo:
 *  - extrae los assets del launcher (fuentes/imágenes) desde el APK a
 *    filesDir/assets/, que es donde recomp-ui los busca en Android
 *    (SDL_AndroidGetInternalStoragePath() + "assets/...").
 *  - instala un manejador de excepciones Java que deja
 *    filesDir/bigrun-crash.log en vez de cerrar en silencio.
 *
 * Selector de ROM: el código nativo (src/android_bridge.c) llama a
 * pickRomFileBlocking() desde el hilo SDL; aquí se abre el selector de
 * documentos de Android (SAF, ACTION_OPEN_DOCUMENT, sin permisos de
 * almacenamiento) y la copia elegida se copia a filesDir/rom/, de
 * donde el launcher la verifica por hash. La ROM nunca va en el APK.
 */
public class MainActivity extends SDLActivity {
    private static final String TAG = "BigRunRecomp";
    private static final int REQ_PICK_ROM = 0xB160;

    private static MainActivity instance;
    private static final String PREFS = "bigrun";
    private static final String PREF_IMMERSIVE = "immersive";
    private CountDownLatch pickLatch;
    private String pickResult;

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        instance = this;
        // Horizontal siempre (launcher y juego): el manifest ya lo pide,
        // pero SDL puede sobrescribirlo al crear ventanas (ver abajo).
        setRequestedOrientation(
                ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        installCrashLogger();
        extractLauncherAssets();
        // Pantalla completa real desde el launcher (immersive), segun
        // lo persistido; el menu Pantalla del juego lo alterna.
        applyImmersive();
        Log.i(TAG, "MainActivity onCreate: assets listos, arrancando SDL");
        super.onCreate(savedInstanceState);
    }

    /**
     * SDL llama a setOrientation() al crear cada ventana y, sin hint de
     * orientaciones, pide FULL_USER para ventanas resizables: el juego
     * arrancaba en vertical aunque el manifest dijera sensorLandscape.
     * Big Run es horizontal siempre; se ignora la petición de SDL.
     */
    /** Preferencia de pantalla completa (defecto: si). La lee el
     *  nativo por JNI para sincronizar la fila del menu Pantalla. */
    public static boolean getBigRunImmersive() {
        MainActivity act = instance;
        if (act == null) return true;
        return act.getSharedPreferences(PREFS, MODE_PRIVATE)
                .getBoolean(PREF_IMMERSIVE, true);
    }

    /** Llamado desde JNI (menu Pantalla): persiste y aplica en AMBOS
     *  sentidos. Antes el toggle era una tecla sintetica al host:
     *  entraba en pantalla completa y ya no volvia a la normalidad. */
    /** Copia el log de rendimiento a Descargas sin PC/adb (menu FPS).
     *  MediaStore en API 29+; en 28, carpeta externa de la app. */
    public static boolean exportPerfLog(String srcPath) {
        MainActivity act = instance;
        if (act == null || srcPath == null) return false;
        try {
            File src = new File(srcPath);
            if (!src.exists()) return false;
            OutputStream out;
            if (Build.VERSION.SDK_INT >= 29) {
                ContentValues cv = new ContentValues();
                cv.put(MediaStore.Downloads.DISPLAY_NAME, "bigrun-perf.log");
                cv.put(MediaStore.Downloads.MIME_TYPE, "text/plain");
                cv.put(MediaStore.Downloads.RELATIVE_PATH,
                        Environment.DIRECTORY_DOWNLOADS);
                Uri uri = act.getContentResolver().insert(
                        MediaStore.Downloads.EXTERNAL_CONTENT_URI, cv);
                if (uri == null) return false;
                out = act.getContentResolver().openOutputStream(uri, "wt");
            } else {
                File dir = act.getExternalFilesDir(
                        Environment.DIRECTORY_DOWNLOADS);
                if (dir == null) return false;
                out = new FileOutputStream(new File(dir, "bigrun-perf.log"));
            }
            if (out == null) return false;
            try (InputStream in = new FileInputStream(src)) {
                byte[] buf = new byte[8192];
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            }
            out.close();
            Toast.makeText(act, "Log en Descargas: bigrun-perf.log",
                    Toast.LENGTH_LONG).show();
            return true;
        } catch (Exception e) {
            Log.w(TAG, "exportPerfLog", e);
            return false;
        }
    }

    public static void setBigRunImmersive(final boolean on) {
        MainActivity act = instance;
        if (act == null) return;
        act.getSharedPreferences(PREFS, MODE_PRIVATE).edit()
                .putBoolean(PREF_IMMERSIVE, on).apply();
        act.runOnUiThread(act::applyImmersive);
        Log.i(TAG, "immersive -> " + on);
    }

    /**
     * Immersive real: sin barra de estado ni de navegacion (reaparecen
     * transitorias al deslizar desde el borde), dibujo en el notch
     * (shortEdges) y contenido a pantalla completa. Al desactivarlo se
     * muestran las barras y el contenido vuelve a encajar entre ellas;
     * SDL recibe el nuevo tamano y el viewport/tactil se recalcula.
     * Se reaplica al recuperar foco porque SDL toca las barras al crear
     * ventanas (launcher y juego) y tras el selector SAF.
     */
    private void applyImmersive() {
        boolean on = getBigRunImmersive();
        Window window = getWindow();
        if (window == null) return;
        WindowManager.LayoutParams attrs = window.getAttributes();
        attrs.layoutInDisplayCutoutMode = on
                ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
                : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_DEFAULT;
        window.setAttributes(attrs);
        View decor = window.getDecorView();
        if (Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(!on);
            WindowInsetsController controller = decor.getWindowInsetsController();
            if (controller != null) {
                if (on) {
                    controller.setSystemBarsBehavior(
                            WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                    controller.hide(WindowInsets.Type.systemBars());
                } else {
                    controller.show(WindowInsets.Type.systemBars());
                }
            }
        } else {
            // API 28-29 (minSdk 28): flags clasicos immersive sticky.
            decor.setSystemUiVisibility(on
                    ? View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                            | View.SYSTEM_UI_FLAG_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    : View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
            if (on) {
                window.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
                window.clearFlags(
                        WindowManager.LayoutParams.FLAG_FORCE_NOT_FULLSCREEN);
            } else {
                window.clearFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
                window.addFlags(
                        WindowManager.LayoutParams.FLAG_FORCE_NOT_FULLSCREEN);
            }
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) applyImmersive();
    }

    @Override
    protected void onResume() {
        super.onResume();
        applyImmersive();
    }

    @Override
    public void setOrientationBis(int w, int h, boolean resizable,
                                  String hint) {
        setRequestedOrientation(
                ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    /**
     * Tras el selector SAF la superficie GL del launcher queda destruida
     * (Android la tira al pasar el selector a primer plano y el hilo SDL
     * estaba bloqueado esperando el resultado): al volver se veía negro.
     * La copia ya quedó importada y persistida en rom.cfg por el puente
     * nativo, así que reiniciamos el proceso automáticamente con aviso;
     * el launcher reabre con la ROM detectada y verificada.
     */
    public static void restartAfterPicker(final boolean imported) {
        MainActivity act = instance;
        if (act == null) return;
        act.runOnUiThread(() -> {
            Toast.makeText(act,
                    imported
                        ? "Copia importada. Reiniciando para aplicarla…"
                        : "Volviendo al launcher…",
                    Toast.LENGTH_LONG).show();
            new Handler(Looper.getMainLooper()).postDelayed(() -> {
                Intent intent = Intent.makeRestartActivityTask(
                        new ComponentName(act, MainActivity.class));
                act.startActivity(intent);
                act.finish();
                Runtime.getRuntime().exit(0);
            }, 900);
        });
    }

    private void installCrashLogger() {
        final Thread.UncaughtExceptionHandler previous =
                Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((thread, error) -> {
            try {
                StringWriter sw = new StringWriter();
                error.printStackTrace(new PrintWriter(sw));
                File log = new File(getFilesDir(), "bigrun-crash.log");
                try (OutputStream out = new FileOutputStream(log, true)) {
                    out.write(("[" + new java.util.Date() + "] hilo "
                            + thread.getName() + "\n" + sw + "\n")
                            .getBytes("UTF-8"));
                }
                Log.e(TAG, "Excepción no capturada; ver bigrun-crash.log", error);
            } catch (Exception ignored) {
            }
            if (previous != null) previous.uncaughtException(thread, error);
        });
    }

    /** Copia assets/launcher-assets/** del APK a filesDir/assets/**. */
    private void extractLauncherAssets() {
        try {
            copyAssetTree("launcher-assets", new File(getFilesDir(), "assets"));
        } catch (Exception e) {
            Log.e(TAG, "No se pudieron extraer los assets del launcher", e);
        }
    }

    private void copyAssetTree(String assetPath, File dstDir) throws Exception {
        String[] children = getAssets().list(assetPath);
        if (children == null || children.length == 0) {
            File parent = dstDir.getParentFile();
            if (parent != null) parent.mkdirs();
            try (InputStream in = getAssets().open(assetPath);
                 OutputStream out = new FileOutputStream(dstDir)) {
                byte[] buf = new byte[65536];
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            }
            return;
        }
        dstDir.mkdirs();
        for (String child : children) {
            copyAssetTree(assetPath + "/" + child, new File(dstDir, child));
        }
    }

    /**
     * Llamado desde JNI (hilo SDL): abre el selector SAF y bloquea hasta
     * que el usuario elige o cancela. Devuelve la ruta local de la copia
     * importada, o null si cancela/falla.
     */
    public static String pickRomFileBlocking() {
        MainActivity act = instance;
        if (act == null) {
            Log.e(TAG, "pickRomFileBlocking sin actividad");
            return null;
        }
        act.pickLatch = new CountDownLatch(1);
        act.pickResult = null;
        act.runOnUiThread(() -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");
            try {
                act.startActivityForResult(intent, REQ_PICK_ROM);
            } catch (Exception e) {
                Log.e(TAG, "No se pudo abrir el selector de documentos", e);
                act.pickLatch.countDown();
            }
        });
        try {
            if (!act.pickLatch.await(10, TimeUnit.MINUTES)) {
                Log.e(TAG, "Selector de ROM: tiempo agotado");
                return null;
            }
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return null;
        }
        Log.i(TAG, "Selector de ROM: " + act.pickResult);
        return act.pickResult;
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_PICK_ROM) return;
        pickResult = null;
        if (resultCode == RESULT_OK && data != null && data.getData() != null) {
            pickResult = importDocument(data.getData());
        }
        if (pickLatch != null) pickLatch.countDown();
    }

    /** Copia el documento elegido a filesDir/rom/<nombre> y da su ruta. */
    private String importDocument(Uri uri) {
        String name = "bigrun.sfc";
        try (Cursor cursor = getContentResolver().query(
                uri, new String[] { OpenableColumns.DISPLAY_NAME },
                null, null, null)) {
            if (cursor != null && cursor.moveToFirst()) {
                String display = cursor.getString(0);
                if (display != null && !display.isEmpty()) {
                    name = display.replaceAll("[^A-Za-z0-9._-]", "_");
                }
            }
        } catch (Exception e) {
            Log.w(TAG, "Sin nombre de documento; uso bigrun.sfc", e);
        }
        File dir = new File(getFilesDir(), "rom");
        dir.mkdirs();
        File dst = new File(dir, name);
        try (InputStream in = getContentResolver().openInputStream(uri);
             OutputStream out = new FileOutputStream(dst)) {
            if (in == null) return null;
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        } catch (Exception e) {
            Log.e(TAG, "No se pudo importar la copia elegida", e);
            return null;
        }
        Log.i(TAG, "Copia importada a " + dst.getAbsolutePath()
                + " (" + dst.length() + " bytes)");
        return dst.getAbsolutePath();
    }

    /**
     * Llamado desde JNI si el host nativo termina con error antes de
     * jugar: muestra el motivo en vez de cerrar en negro y en silencio.
     * Bloquea el hilo SDL hasta que el usuario pulsa Cerrar.
     */
    public static void showFatalErrorBlocking(final String message) {
        MainActivity act = instance;
        Log.e(TAG, "Error fatal nativo: " + message);
        if (act == null) return;
        final CountDownLatch latch = new CountDownLatch(1);
        act.runOnUiThread(() -> {
            try {
                new AlertDialog.Builder(act)
                        .setTitle("BigRunRecomp no pudo arrancar")
                        .setMessage(message
                                + "\n\nRegistro: bigrun.log y bigrun-crash.log"
                                + " en los datos internos de la app."
                                + " También puedes capturar: adb logcat -s BigRunRecomp")
                        .setCancelable(false)
                        .setPositiveButton("Cerrar", (d, w) -> latch.countDown())
                        .show();
            } catch (Exception e) {
                Log.e(TAG, "No se pudo mostrar el diálogo de error", e);
                latch.countDown();
            }
        });
        try {
            latch.await(10, TimeUnit.MINUTES);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
    }
}
