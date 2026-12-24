package io.github.fthomys.the_found_expedition;

import android.os.Process;

import org.libsdl.app.SDLActivity;

/** The game, started by LauncherActivity with the options it would give the program elsewhere. */
public class GameActivity extends SDLActivity {
    static final String OPTIONS = "options";

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    @Override
    protected String[] getArguments() {
        String[] options = getIntent().getStringArrayExtra(OPTIONS);
        return options != null ? options : new String[0];
    }

    /** Called from runtime/android.c when the game is over, with the code the program ends with. */
    public void ended(int code) {
        setResult(RESULT_FIRST_USER + code);
        finish();
    }

    // The game's threads are still there, and its variables would be old at the next start.
    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (isFinishing())
            Process.killProcess(Process.myPid());
    }
}
