package io.github.fthomys.the_found_expedition;

import android.graphics.Insets;
import android.os.Bundle;
import android.os.Process;
import android.system.ErrnoException;
import android.system.Os;
import android.view.WindowInsets;

import java.util.ArrayList;

import org.libsdl.app.SDLActivity;

/** The game, started by LauncherActivity with the options it would give the program elsewhere. */
public class GameActivity extends SDLActivity {
    static final String OPTIONS = "options";

    private static native void cutoutChanged(int left, int top, int right, int bottom);

    /** SDL's safe area leaves out the edges for Android's gestures as well, which a picture does not have to. */
    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (mLayout == null)
            return;
        mLayout.setOnApplyWindowInsetsListener((view, insets) -> {
            Insets camera = insets.getInsets(WindowInsets.Type.displayCutout());
            cutoutChanged(camera.left, camera.top, camera.right, camera.bottom);
            return view.onApplyWindowInsets(insets);
        });
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    @Override
    protected String[] getArguments() {
        ArrayList<String> options = new ArrayList<>();
        String[] given = getIntent().getStringArrayExtra(OPTIONS);
        for (String option : given != null ? given : new String[0]) {
            // Only a test has these: FE_GPU_DEBUG=1 and the like (LauncherActivity.withTestOptions).
            if (option.matches("(FE|RECOMP)_[A-Z_0-9]+=.*"))
                setVariable(option.substring(0, option.indexOf('=')), option.substring(option.indexOf('=') + 1));
            else
                options.add(option);
        }
        return options.toArray(new String[0]);
    }

    private static void setVariable(String name, String value) {
        try {
            Os.setenv(name, value, true);
        } catch (ErrnoException e) {
            throw new IllegalArgumentException(name, e);
        }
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
