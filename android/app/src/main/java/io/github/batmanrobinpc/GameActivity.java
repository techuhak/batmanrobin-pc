package io.github.batmanrobinpc;

import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.Uri;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * The app's only screen. SDL's own activity does nearly everything (the window, touch, controllers,
 * sound); this adds the one thing SDL2 lacks on Android: choosing a file.
 *
 * Its other half is recomp/platform/native/android_host.cpp, which calls dataDir() and pickRom() by name.
 */
public class GameActivity extends SDLActivity {
    private static final int PICK_ROM = 1001;           // tells our picker's answer from any other
    private static final long MAX_ROM = 8 * 1024 * 1024; // the cartridge is far smaller

    /** Tells the C++ side the picker's answer: the copied file's path, or why there is none. */
    private static native void nativeRomPicked(String path, String error);

    /** The C/C++ libraries to load, in this order: the game needs SDL2 to be there already. */
    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }

    /** The app's own folder. The "external" one can be reached from a PC over USB; no permission needed. */
    public String dataDir() {
        File dir = getExternalFilesDir(null);
        if (dir == null || !dir.canWrite()) dir = getFilesDir();
        return dir.getAbsolutePath();
    }

    /** Called from the game's thread; anything on screen has to be done on Android's UI thread. */
    public void pickRom() {
        runOnUiThread(() -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");   // Android has no type for Genesis ROMs
            try {
                startActivityForResult(intent, PICK_ROM);
            } catch (ActivityNotFoundException e) {   // many TVs have no file picker
                nativeRomPicked(null, "No file picker here. Copy the ROM to " + dataDir() + " and restart.");
            }
        });
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK_ROM) return;
        if (result != RESULT_OK || data == null || data.getData() == null) return;   // cancelled
        final Uri chosen = data.getData();
        // The file may be in the cloud, so reading it can be slow: not on the UI thread.
        new Thread(() -> copyRom(chosen)).start();
    }

    /**
     * Android gives permission to read the chosen file, not its path, and C++ needs a path. So the ROM is
     * copied into the app's folder, which also means it only has to be chosen once.
     */
    private void copyRom(Uri chosen) {
        File done = new File(dataDir(), "rom.bin");
        File part = new File(dataDir(), "rom.part");   // renamed when complete, so a failure can't spoil the old one
        try {
            try (InputStream in = getContentResolver().openInputStream(chosen);
                 OutputStream out = new FileOutputStream(part)) {
                if (in == null) throw new IOException("it can't be opened");
                byte[] buffer = new byte[65536];
                long total = 0;
                int n;
                while ((n = in.read(buffer)) > 0) {
                    total += n;
                    if (total > MAX_ROM) throw new IOException("it is too big to be the ROM");
                    out.write(buffer, 0, n);
                }
            }
            if (!part.renameTo(done)) throw new IOException("it can't be saved");
            nativeRomPicked(done.getAbsolutePath(), null);
        } catch (IOException | SecurityException e) {
            part.delete();
            nativeRomPicked(null, "Could not read that file: " + e.getMessage());
        }
    }
}
