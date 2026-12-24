package io.github.fthomys.the_found_expedition;

import android.Manifest;
import android.app.ActivityManager;
import android.content.Intent;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.os.Process;
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.util.Log;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

import org.libsdl.app.SDLActivity;

/** The launcher. What runtime/android.c calls here comes from the program's own thread. */
public class LauncherActivity extends SDLActivity {
    private static final String TAG = "FoundExpedition";
    private static final String STORAGE = "com.android.externalstorage.documents";
    private static final int GAME = 4100, FOLDER = 4101, NOTIFY = 4102, DISC = 4103, SAVE = 4104;
    private boolean askedToNotify;
    private volatile HttpURLConnection fetching;
    private volatile String fetched;

    private static native void gameEnded(int code);
    private static native void filePicked(String address, boolean save);
    private static native void folderPicked(String path, boolean elsewhere);

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    @Override
    protected String[] getArguments() {
        return new String[] { "--home", getFilesDir().getPath() };
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (isFinishing())
            Process.killProcess(Process.myPid());
    }

    public void ended(int code) {
        finishAndRemoveTask();
    }

    /** A phone with 12 GB says 10.8 to 11.5 of them are there. Qualcomm names its fast processors SM8 and a number. */
    public boolean isWeak() {
        ActivityManager.MemoryInfo memory = new ActivityManager.MemoryInfo();
        getSystemService(ActivityManager.class).getMemoryInfo(memory);
        if (memory.totalMem < 10L << 30)
            return true;
        String chip = Build.VERSION.SDK_INT >= 31 ? Build.SOC_MODEL : "";
        return chip.matches("SM\\d{4}.*") && Integer.parseInt(chip.substring(2, 6)) < 8550;
    }

    /** How far a disc is, from 0 to 1000. */
    public void showWork(String title, String text, int done) {
        runOnUiThread(() -> {
            if (Build.VERSION.SDK_INT >= 33 && !askedToNotify
                && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
                askedToNotify = true;
                requestPermissions(new String[] { Manifest.permission.POST_NOTIFICATIONS }, NOTIFY);
            }
            try {
                PrepareService.show(this, title, text, done);
            } catch (RuntimeException e) {
                Log.w(TAG, "the work goes on without a service", e);
            }
        });
    }

    public void endWork() {
        runOnUiThread(() -> PrepareService.end(this));
    }

    public void startGame(String[] options) {
        runOnUiThread(() -> startActivityForResult(
            new Intent(this, GameActivity.class).putExtra(GameActivity.OPTIONS, withTestOptions(options)), GAME));
    }

    /** For tests, and only in a build that can be debugged, as any app may send this: more options for the game and
     *  variables for its environment (docs/android.md). */
    private String[] withTestOptions(String[] options) {
        String[] more = getIntent().getStringArrayExtra("options");
        if (more == null || (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) == 0)
            return options;
        String[] all = java.util.Arrays.copyOf(options, options.length + more.length);
        System.arraycopy(more, 0, all, options.length, more.length);
        return all;
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
    }

    private static void copy(InputStream input, File file) throws IOException {
        try (InputStream in = input; OutputStream out = new FileOutputStream(file)) {
            byte[] part = new byte[1 << 16];
            for (int size; (size = in.read(part)) > 0; )
                out.write(part, 0, size);
        }
    }

    private static void delete(File file) {
        File[] inside = file.listFiles();
        if (inside != null)
            for (File each : inside)
                delete(each);
        file.delete();
    }

    /** The headers, addresses and hooks the translator reads, which need paths. The stamp comes last, so that a copy
     *  that was cut short is made again. */
    public String unpackTranslator() {
        File folder = new File(getFilesDir(), "translator"), stamp = new File(folder, "stamp.txt");
        try (BufferedReader list = new BufferedReader(new InputStreamReader(getAssets().open("translator.txt")))) {
            byte[] build = list.readLine().getBytes(StandardCharsets.UTF_8);
            if (!stamp.exists() || !java.util.Arrays.equals(build, Files.readAllBytes(stamp.toPath()))) {
                delete(folder);
                for (String name; (name = list.readLine()) != null; ) {
                    File to = new File(folder, name);
                    to.getParentFile().mkdirs();
                    copy(getAssets().open("translator/" + name), to);
                }
                Files.write(stamp.toPath(), build);
            }
            return folder.getPath();
        } catch (IOException e) {
            Log.e(TAG, "cannot unpack the translator", e);
            return null;
        }
    }

    public boolean hasAccess() {
        return Environment.isExternalStorageManager();
    }

    /** Android's page where the player allows it; hasAccess() tells how it went. */
    public void askAccess() {
        runOnUiThread(() -> {
            try {
                startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                    Uri.parse("package:" + getPackageName())));
            } catch (RuntimeException e) {
                Log.w(TAG, "no page for this app alone", e);
                try {
                    startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                } catch (RuntimeException f) {
                    Log.e(TAG, "no page for the access to all files", f);
                }
            }
        });
    }

    /** What tools/android.py was given: "dev", a nightly's name or a release's. */
    public String versionName() {
        try {
            return getPackageManager().getPackageInfo(getPackageName(), 0).versionName;
        } catch (PackageManager.NameNotFoundException e) {
            return "";
        }
    }

    /** Gets a file from the net on a thread of its own; fetchEnded() tells when it is there. */
    public void startFetch(String from, String to, String accept) {
        fetched = null;
        new Thread(() -> {
            String wrong = "";
            try {
                HttpURLConnection connection = (HttpURLConnection) new URL(from).openConnection();
                fetching = connection;
                connection.setConnectTimeout(15000);
                connection.setReadTimeout(30000);
                connection.setRequestProperty("User-Agent", "the-found-expedition");
                connection.setRequestProperty("Accept", accept);
                if (connection.getResponseCode() != 200)
                    throw new IOException("answer " + connection.getResponseCode());
                copy(connection.getInputStream(), new File(to));
            } catch (IOException | RuntimeException e) {
                wrong = e.toString();
            }
            fetching = null;
            fetched = wrong;
        }, "fetch").start();
    }

    public void stopFetch() {
        HttpURLConnection connection = fetching;
        if (connection != null)
            new Thread(connection::disconnect).start();
    }

    /** Null while it goes on, then what went wrong, or an empty text. */
    public String fetchEnded() {
        return fetched;
    }

    /** Any kind of file: Android has none for disc images and saved games. */
    public void pickFile(boolean save) {
        runOnUiThread(() -> {
            try {
                startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("*/*").putExtra(DocumentsContract.EXTRA_INITIAL_URI,
                        DocumentsContract.buildDocumentUri(STORAGE, "primary:Download")), save ? SAVE : DISC);
            } catch (RuntimeException e) {
                Log.e(TAG, "no file picker", e);
            }
        });
    }

    public String usualFolder() {
        return new File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOCUMENTS),
            "The Found Expedition").getPath();
    }

    public void pickFolder() {
        runOnUiThread(() -> {
            try {
                startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).putExtra(
                    DocumentsContract.EXTRA_INITIAL_URI, DocumentsContract.buildDocumentUri(STORAGE, "primary:Documents")),
                    FOLDER);
            } catch (RuntimeException e) {
                Log.e(TAG, "no folder picker", e);
                folderPicked(null, false);
            }
        });
    }

    /** The picker answers with a tree of documents; on the device's own storage its name is the path. */
    private static String pathOf(Uri tree) {
        if (!STORAGE.equals(tree.getAuthority()))
            return null;
        String[] parts = DocumentsContract.getTreeDocumentId(tree).split(":", 2);
        if (parts.length < 2)
            return null;
        File volume = parts[0].equals("primary") ? Environment.getExternalStorageDirectory()
            : parts[0].equals("home") ? Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOCUMENTS)
            : new File("/storage", parts[0]);
        return parts[1].isEmpty() ? volume.getPath() : new File(volume, parts[1]).getPath();
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        if (request == GAME) {
            gameEnded(result >= RESULT_FIRST_USER ? result - RESULT_FIRST_USER : -1);
        } else if (request == DISC || request == SAVE) {
            if (result == RESULT_OK && data != null && data.getData() != null)
                filePicked(data.getData().toString(), request == SAVE);
        } else if (request == FOLDER) {
            Uri tree = result == RESULT_OK && data != null ? data.getData() : null;
            String path = tree != null ? pathOf(tree) : null;
            folderPicked(path, tree != null && path == null);
        } else {
            super.onActivityResult(request, result, data);
        }
    }
}
