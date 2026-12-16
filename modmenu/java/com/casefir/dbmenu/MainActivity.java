package com.casefir.dbmenu;

import android.app.Activity;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.Bundle;
import android.text.InputType;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.ByteArrayOutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipFile;

public class MainActivity extends Activity {
    private static final int BG = Color.rgb(16, 14, 28);
    private static final int CARD = Color.rgb(30, 27, 48);
    private static final int PURPLE = Color.rgb(150, 90, 255);
    private static final int CYAN = Color.rgb(40, 210, 255);
    private static final int TEXT = Color.rgb(238, 238, 250);
    private static final int MUTED = Color.rgb(160, 160, 185);

    private final List<Button> gameButtons = new ArrayList<>();
    private LinearLayout gameList;
    private TextView selectionText;
    private TextView statusText;
    private EditText packageEdit;
    private String selectedPackage = "";

    private CheckBox speedOn, gravOn, freezeOn, fpsOn, tagOn;
    private SeekBar speedBar, gravBar;
    private TextView speedValue, gravValue;

    private Button injectButton, removeButton;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        setContentView(buildUi());
        scanGames();
    }

    private int dp(int v) {
        return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics());
    }

    private TextView label(String text, int sizeSp, int color, boolean bold) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(color);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, sizeSp);
        if (bold) tv.setTypeface(Typeface.DEFAULT_BOLD);
        return tv;
    }

    private Button button(String text, int bg) {
        Button b = new Button(this);
        b.setText(text);
        b.setTextColor(TEXT);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        b.setAllCaps(false);
        b.setBackgroundColor(bg);
        b.setPadding(dp(16), dp(10), dp(16), dp(10));
        return b;
    }

    private View buildUi() {
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(BG);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(24), dp(20), dp(24), dp(24));
        scroll.addView(root);

        root.addView(label("DBroot Mod Menu", 28, PURPLE, true));
        TextView sub = label("Injectable mod menu for Gorilla Tag fan games (Unity IL2CPP, arm64). Requires root.", 14, MUTED, false);
        sub.setPadding(0, dp(4), 0, dp(14));
        root.addView(sub);

        root.addView(label("1. Select game", 18, CYAN, true));
        selectionText = label("No game selected", 14, TEXT, false);
        selectionText.setPadding(0, dp(4), 0, dp(6));
        root.addView(selectionText);
        gameList = new LinearLayout(this);
        gameList.setOrientation(LinearLayout.VERTICAL);
        root.addView(gameList);
        Button rescan = button("Scan installed games", Color.rgb(45, 40, 72));
        rescan.setOnClickListener(v -> scanGames());
        root.addView(rescan);

        packageEdit = new EditText(this);
        packageEdit.setHint("or type package name (e.g. com.example.gorillatagfan)");
        packageEdit.setHintTextColor(MUTED);
        packageEdit.setTextColor(TEXT);
        packageEdit.setSingleLine(true);
        packageEdit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        packageEdit.setBackgroundColor(CARD);
        packageEdit.setPadding(dp(12), dp(10), dp(12), dp(10));
        root.addView(packageEdit);

        View spacer = new View(this);
        spacer.setLayoutParams(new LinearLayout.LayoutParams(1, dp(16)));
        root.addView(spacer);

        root.addView(label("2. Mods", 18, CYAN, true));

        LinearLayout speedRow = new LinearLayout(this);
        speedRow.setOrientation(LinearLayout.VERTICAL);
        speedRow.setBackgroundColor(CARD);
        speedRow.setPadding(dp(12), dp(8), dp(12), dp(8));
        speedOn = new CheckBox(this);
        speedOn.setText("Speed Boost");
        speedOn.setTextColor(TEXT);
        speedOn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        speedOn.setChecked(true);
        speedRow.addView(speedOn);
        speedValue = label("2.0x", 13, CYAN, false);
        speedRow.addView(speedValue);
        speedBar = new SeekBar(this);
        speedBar.setMax(12);
        speedBar.setProgress(4); // 1.0 + 4*0.25 = 2.0x
        speedBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                speedValue.setText(String.format(Locale.US, "%.2fx", 1.0f + p * 0.25f));
            }
            public void onStartTrackingTouch(SeekBar sb) {}
            public void onStopTrackingTouch(SeekBar sb) {}
        });
        speedRow.addView(speedBar);
        root.addView(speedRow);

        LinearLayout gravRow = new LinearLayout(this);
        gravRow.setOrientation(LinearLayout.VERTICAL);
        gravRow.setBackgroundColor(CARD);
        gravRow.setPadding(dp(12), dp(8), dp(12), dp(8));
        gravOn = new CheckBox(this);
        gravOn.setText("Low Gravity");
        gravOn.setTextColor(TEXT);
        gravOn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        gravRow.addView(gravOn);
        gravValue = label("0.5x gravity", 13, CYAN, false);
        gravRow.addView(gravValue);
        gravBar = new SeekBar(this);
        gravBar.setMax(10);
        gravBar.setProgress(5);
        gravBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar sb, int p, boolean fromUser) {
                gravValue.setText(String.format(Locale.US, "%.1fx gravity", p * 0.1f));
            }
            public void onStartTrackingTouch(SeekBar sb) {}
            public void onStopTrackingTouch(SeekBar sb) {}
        });
        gravRow.addView(gravBar);
        root.addView(gravRow);

        freezeOn = new CheckBox(this);
        freezeOn.setText("Freeze Time");
        freezeOn.setTextColor(TEXT);
        freezeOn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        freezeOn.setBackgroundColor(CARD);
        freezeOn.setPadding(dp(12), dp(8), dp(12), dp(8));
        root.addView(freezeOn);

        fpsOn = new CheckBox(this);
        fpsOn.setText("FPS Unlock (disable vSync)");
        fpsOn.setTextColor(TEXT);
        fpsOn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        fpsOn.setBackgroundColor(CARD);
        fpsOn.setPadding(dp(12), dp(8), dp(12), dp(8));
        root.addView(fpsOn);

        tagOn = new CheckBox(this);
        tagOn.setText("Tag All (best effort, game specific)");
        tagOn.setTextColor(TEXT);
        tagOn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        tagOn.setBackgroundColor(CARD);
        tagOn.setPadding(dp(12), dp(8), dp(12), dp(8));
        root.addView(tagOn);

        View spacer2 = new View(this);
        spacer2.setLayoutParams(new LinearLayout.LayoutParams(1, dp(16)));
        root.addView(spacer2);

        root.addView(label("3. Inject", 18, CYAN, true));
        LinearLayout actionRow = new LinearLayout(this);
        actionRow.setOrientation(LinearLayout.HORIZONTAL);
        injectButton = button("INJECT MOD MENU", PURPLE);
        LinearLayout.LayoutParams lp1 = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        lp1.setMargins(0, 0, dp(8), 0);
        injectButton.setLayoutParams(lp1);
        injectButton.setOnClickListener(v -> doInject());
        actionRow.addView(injectButton);

        removeButton = button("REMOVE", Color.rgb(70, 40, 60));
        removeButton.setOnClickListener(v -> doRemove());
        actionRow.addView(removeButton);
        root.addView(actionRow);

        statusText = label("Idle.", 13, MUTED, false);
        statusText.setPadding(0, dp(10), 0, 0);
        statusText.setTextIsSelectable(true);
        root.addView(statusText);

        return scroll;
    }

    private File extractAsset(String name) throws Exception {
        File f = new File(getFilesDir(), name);
        try (InputStream in = getAssets().open(name);
             FileOutputStream out = new FileOutputStream(f)) {
            byte[] buf = new byte[16384];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        }
        f.setReadable(true, false);
        f.setExecutable(true, false);
        return f;
    }

    private String runSu(String script) {
        try {
            ProcessBuilder pb = new ProcessBuilder("su", "-c", script);
            pb.redirectErrorStream(true);
            Process p = pb.start();
            ByteArrayOutputStream bos = new ByteArrayOutputStream();
            InputStream in = p.getInputStream();
            byte[] buf = new byte[4096];
            int n;
            while ((n = in.read(buf)) > 0) bos.write(buf, 0, n);
            p.waitFor();
            String out = bos.toString("UTF-8").trim();
            return out.isEmpty() ? "(no output, exit " + p.exitValue() + ")" : out;
        } catch (Exception e) {
            return "root shell error: " + e;
        }
    }

    private void setStatus(String s) {
        runOnUiThread(() -> statusText.setText(s));
    }

    private void scanGames() {
        setStatus("Scanning installed apps for Unity IL2CPP games...");
        new Thread(() -> {
            List<String[]> found = new ArrayList<>();
            try {
                PackageManager pm = getPackageManager();
                List<ApplicationInfo> apps = pm.getInstalledApplications(0);
                for (ApplicationInfo ai : apps) {
                    if (ai.packageName.equals(getPackageName())) continue;
                    String label = String.valueOf(pm.getApplicationLabel(ai));
                    String hay = (label + " " + ai.packageName).toLowerCase(Locale.US);
                    boolean nameHit = hay.contains("gorilla") || hay.contains("monke") ||
                            hay.contains("gtag") || hay.contains("gorilla tag") ||
                            hay.contains("tag fan") || hay.contains("fan game");
                    if (!nameHit) continue;
                    boolean il2cpp = false;
                    try (ZipFile z = new ZipFile(ai.sourceDir)) {
                        il2cpp = z.getEntry("lib/arm64-v8a/libil2cpp.so") != null;
                    } catch (Exception ignored) {}
                    if (il2cpp) found.add(new String[]{label, ai.packageName});
                }
            } catch (Exception e) {
                setStatus("Scan error: " + e);
            }
            final List<String[]> results = found;
            runOnUiThread(() -> {
                gameList.removeAllViews();
                if (results.isEmpty()) {
                    gameList.addView(label("No Gorilla Tag fan games found. Type the package name below.", 13, MUTED, false));
                } else {
                    for (String[] item : results) {
                        Button b = button(item[0] + "  (" + item[1] + ")", Color.rgb(45, 40, 72));
                        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
                        lp.setMargins(0, dp(3), 0, dp(3));
                        b.setLayoutParams(lp);
                        b.setOnClickListener(v -> {
                            selectedPackage = item[1];
                            packageEdit.setText(item[1]);
                            selectionText.setText("Selected: " + item[0] + " (" + item[1] + ")");
                        });
                        gameList.addView(b);
                        gameButtons.add(b);
                    }
                }
                setStatus("Found " + results.size() + " Gorilla Tag fan game(s).");
            });
        }).start();
    }

    private String buildCfg() {
        float speed = 1.0f + speedBar.getProgress() * 0.25f;
        float grav = gravBar.getProgress() * 0.1f;
        return String.format(Locale.US,
                "speed_on=%d\nspeed=%.2f\ngrav_on=%d\ngrav=%.1f\nfreeze=%d\nfps=%d\ntag=%d\n",
                speedOn.isChecked() ? 1 : 0, speed,
                gravOn.isChecked() ? 1 : 0, grav,
                freezeOn.isChecked() ? 1 : 0,
                fpsOn.isChecked() ? 1 : 0,
                tagOn.isChecked() ? 1 : 0);
    }

    private void doInject() {
        String pkg = packageEdit.getText().toString().trim();
        if (pkg.isEmpty()) pkg = selectedPackage;
        if (!pkg.matches("[A-Za-z0-9_.]+")) {
            setStatus("Enter a valid package name first.");
            return;
        }
        final String target = pkg;
        setStatus("Preparing injection into " + target + "...");
        injectButton.setEnabled(false);
        new Thread(() -> {
            try {
                extractAsset("libdbmenu.so");
                extractAsset("dbinject");
                extractAsset("dbinput");
            } catch (Exception e) {
                setStatus("Asset extract failed: " + e);
                runOnUiThread(() -> injectButton.setEnabled(true));
                return;
            }
            String cfg = buildCfg();
            String script =
                    "set -e\n" +
                    "PKG='" + target + "'\n" +
                    "D=/data/local/tmp/dbroot\n" +
                    "APP=/data/user/0/casefir.db.modmenu/files\n" +
                    "USER_DIR=/data/user/0/$PKG/files\n" +
                    "mkdir -p $D\n" +
                    "cp $APP/libdbmenu.so $D/libdbmenu.so\n" +
                    "cp $APP/dbinject $D/dbinject\n" +
                    "cp $APP/dbinput $D/dbinput\n" +
                    "chmod 755 $D/dbinject $D/dbinput\n" +
                    "chmod 644 $D/libdbmenu.so\n" +
                    "for p in $(pidof dbinput 2>/dev/null); do kill $p 2>/dev/null || true; done\n" +
                    "mkdir -p $USER_DIR\n" +
                    "UID=$(stat -c %u /data/user/0/$PKG)\n" +
                    "GID=$(stat -c %g /data/user/0/$PKG)\n" +
                    "cat > $USER_DIR/dbroot_modmenu.cfg <<'EOFCFG'\n" + cfg + "EOFCFG\n" +
                    "chown $UID:$GID $USER_DIR/dbroot_modmenu.cfg\n" +
                    "chmod 600 $USER_DIR/dbroot_modmenu.cfg\n" +
                    ": > $USER_DIR/dbroot_modmenu_input\n" +
                    "chown $UID:$GID $USER_DIR/dbroot_modmenu_input\n" +
                    "chmod 600 $USER_DIR/dbroot_modmenu_input\n" +
                    "restorecon $USER_DIR/dbroot_modmenu.cfg $USER_DIR/dbroot_modmenu_input 2>/dev/null || true\n" +
                    "am force-stop $PKG\n" +
                    "sleep 1\n" +
                    "COMP=$(cmd package resolve-activity --brief $PKG 2>/dev/null | tail -n 1)\n" +
                    "if [ -n \"$COMP\" ] && [ \"$COMP\" != \"No activity found\" ]; then am start -n \"$COMP\" >/dev/null 2>&1; else monkey -p $PKG -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1; fi\n" +
                    "sleep 4\n" +
                    "PID=$(pidof $PKG | awk '{print $1}')\n" +
                    "if [ -z \"$PID\" ]; then echo 'ERROR: game process not running'; exit 1; fi\n" +
                    "OUT=$($D/dbinject $PID $D/libdbmenu.so 2>&1) || { echo \"$OUT\"; exit 1; }\n" +
                    "echo \"$OUT\"\n" +
                    "nohup $D/dbinput $USER_DIR/dbroot_modmenu_input >/dev/null 2>&1 &\n" +
                    "echo \"INJECTED into $PKG (pid $PID)\"\n";
            String out = runSu(script);
            final String msg = out;
            runOnUiThread(() -> {
                statusText.setText(msg);
                injectButton.setEnabled(true);
            });
        }).start();
    }

    private void doRemove() {
        String pkg = packageEdit.getText().toString().trim();
        if (pkg.isEmpty()) pkg = selectedPackage;
        if (!pkg.matches("[A-Za-z0-9_.]+")) {
            setStatus("Select or enter a package name first.");
            return;
        }
        final String target = pkg;
        new Thread(() -> {
            String script =
                    "for p in $(pidof dbinput 2>/dev/null); do kill $p 2>/dev/null || true; done\n" +
                    "am force-stop '" + target + "'\n" +
                    "echo 'Removed mod menu from " + target + " (restart the game).'\n";
            String out = runSu(script);
            setStatus(out);
        }).start();
    }
}
