package org.popcap.bridge;

import android.app.NativeActivity;
import android.content.Context;
import android.graphics.Color;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.PointerIcon;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.PopupWindow;
import android.widget.TextView;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputConnectionWrapper;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;

/**
 * Give a native game a genuine Android InputConnection. The game draws the
 * field and caret; a one-pixel editor outside the playfield receives the IME.
 * Many keyboards commit composing text and never emit any AKEYCODE_* events.
 */
public final class GameActivity extends NativeActivity {
    static { System.loadLibrary("game"); }
    private static native void postKey(int virtualKey, int character);
    private View nativeView;
    private GameEditor editor;
    private boolean active;
    private boolean wantKeyboard;
    private String mirror = "";
    private final Runnable showKeyboard = new Runnable() {
        @Override public void run() {
            if (!active || !wantKeyboard || editor == null || !editor.hasWindowFocus()) return;
            editor.requestFocus();
            InputMethodManager imm = (InputMethodManager)getSystemService(INPUT_METHOD_SERVICE);
            if (imm != null) imm.showSoftInput(editor, 0);
            if (android.os.Build.VERSION.SDK_INT >= 30) {
                WindowInsetsController controller = editor.getWindowInsetsController();
                if (controller != null) controller.show(WindowInsets.Type.ime());
            }
            editor.removeCallbacks(checkIme);
            imeDeadline = android.os.SystemClock.uptimeMillis() + 1800;
            editor.postDelayed(checkIme, 200);
        }
    };

    // Hide only the Android pointer within app-owned windows. Native hit
    // testing, the in-game name caret, directional arrows and the user's
    // system keyboard are separate. Do not capture or warp the mouse.
    private void hidePointer(View root) {
        if (root == null) return;
        root.setPointerIcon(PointerIcon.getSystemIcon(this, PointerIcon.TYPE_NULL));
        if (root instanceof ViewGroup) {
            ViewGroup children = (ViewGroup)root;
            for (int i = 0; i < children.getChildCount(); ++i) hidePointer(children.getChildAt(i));
        }
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        // NativeActivity sets ADJUST_RESIZE in super.onCreate, overriding XML.
        getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING);
        nativeView = getWindow().getDecorView().findFocus();
        if (nativeView == null) nativeView = findViewById(android.R.id.content);
        editor = new GameEditor(this);
        editor.setVisibility(View.GONE);
        editor.setBackgroundColor(Color.TRANSPARENT);
        editor.setTextColor(Color.TRANSPARENT);
        editor.setCursorVisible(false);
        editor.setAlpha(0f);
        editor.setSingleLine(true);
        editor.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS);
        editor.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        editor.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_FULLSCREEN
                | EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING);
        editor.setFilters(new InputFilter[]{new InputFilter.LengthFilter(64)});
        editor.setSaveEnabled(false);
        editor.setOnEditorActionListener(new android.widget.TextView.OnEditorActionListener() {
            @Override public boolean onEditorAction(android.widget.TextView view, int id, KeyEvent event) {
                if (event == null || event.getAction() == KeyEvent.ACTION_DOWN) done();
                return true;
            }
        });
        editor.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int n, int after) {}
            @Override public void onTextChanged(CharSequence s, int a, int before, int n) {}
            @Override public void afterTextChanged(Editable content) {
                if (!active) return;
                StringBuilder ascii = new StringBuilder();
                for (int i = 0; i < content.length(); ++i) {
                    char c = content.charAt(i);
                    if (c >= 32 && c <= 126) ascii.append(c);
                }
                String next = ascii.toString();
                // Replay only the changed suffix. Handles replacing composing
                // spans and paste without typing the old prefix twice.
                int common = 0;
                while (common < mirror.length() && common < next.length()
                        && mirror.charAt(common) == next.charAt(common)) ++common;
                for (int i = mirror.length(); i > common; --i) postKey(8, 8);
                for (int i = common; i < next.length(); ++i) {
                    char c = next.charAt(i);
                    int vk = c >= 'a' && c <= 'z' ? c - 32 : c;
                    if (c == '.') vk=0xbe;
                    if (c == ',') vk=0xbc;
                    if (c == '-' || c == '_') vk=0xbd;
                    if (c == '\'') vk=0xde;
                    postKey(vk, c);
                }
                mirror = next;
            }
        });
        addContentView(editor, new FrameLayout.LayoutParams(1, 1, Gravity.TOP | Gravity.END));
        hidePointer(getWindow().getDecorView());
    }

    // Called via JNI on the UI looper by the native text-widget watcher.
    public void setGameKeyboard(boolean show) {
        if (editor == null || isFinishing() || isDestroyed()) return;
        editor.removeCallbacks(showKeyboard);
        editor.removeCallbacks(checkIme);
        wantKeyboard = show;
        InputMethodManager imm = (InputMethodManager)getSystemService(INPUT_METHOD_SERVICE);
        if (show) {
            if (!active) {
                mirror = "";
                editor.setText("");
                editor.setVisibility(View.VISIBLE);
                editor.requestFocus();
                active = true;
                if (imm != null) imm.restartInput(editor);
            }
            editor.post(showKeyboard);
        } else {
            active = false;
            dismissPad();
            if (imm != null) imm.hideSoftInputFromWindow(editor.getWindowToken(), 0);
            editor.clearFocus();
            editor.setVisibility(View.GONE);
            if (nativeView != null) nativeView.requestFocus();
        }
    }

    private void done() {
        if (!active) return;
        postKey(13, 13);
        setGameKeyboard(false);
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) hidePointer(getWindow().getDecorView());
        if (!focused && editor != null) {
            editor.removeCallbacks(checkIme);
            dismissPad();
        }
        if (focused && editor != null && active && wantKeyboard) editor.post(showKeyboard);
    }

    // If no installed IME can draw, the original name dialog must still be
    // usable. NativeActivity directs touches to the game's AInputQueue, so a
    // separate, non-focusable *application* popup receives fallback key taps.
    // This uses only our window token and needs no overlay permission.
    private PopupWindow keypad;
    private LinearLayout padContent;
    private boolean caps, digits;
    private long imeDeadline;
    private boolean keyboardOccupiesScreen() {
        View decor = getWindow().getDecorView();
        if (android.os.Build.VERSION.SDK_INT >= 30) {
            WindowInsets insets = decor.getRootWindowInsets();
            if (insets != null) {
                int mask = WindowInsets.Type.ime();
                return insets.isVisible(mask) && insets.getInsets(mask).bottom > 0;
            }
        }
        android.graphics.Rect visible = new android.graphics.Rect();
        decor.getWindowVisibleDisplayFrame(visible);
        int h = decor.getHeight();
        return h > 0 && h - visible.bottom > h / 6;
    }
    private final Runnable checkIme = new Runnable() {
        @Override public void run() {
            if (!active || !wantKeyboard || isFinishing() || isDestroyed()
                    || !editor.isAttachedToWindow() || !editor.hasWindowFocus()) {
                dismissPad();
                return;
            }
            if (keyboardOccupiesScreen()) {
                // Use the system keyboard whenever possible. Do not reopen the
                // pad on Back: tapping the guest field starts a new request.
                dismissPad();
                return;
            }
            if (android.os.SystemClock.uptimeMillis() >= imeDeadline) {
                if (keypad == null) showPad();
                // A slow IME can still appear. Let it take over cleanly.
                editor.postDelayed(this, 400);
            } else {
                editor.postDelayed(this, 200);
            }
        }
    };
    private void dismissPad() {
        if (keypad != null) keypad.dismiss();
        keypad = null;
        padContent = null;
    }
    private void addPadKey(LinearLayout row, final String text, final String action, float weight) {
        TextView label = new TextView(this);
        label.setText(text);
        label.setContentDescription(action);
        label.setGravity(Gravity.CENTER);
        label.setSingleLine();
        label.setPadding(2,0,2,0);
        label.setTextColor(Color.WHITE);
        label.setAutoSizeTextTypeUniformWithConfiguration(11, 22, 1, android.util.TypedValue.COMPLEX_UNIT_SP);
        int color = action.equals("Done") ? 0xff10695e : action.length() > 1 ? 0xff38536a : 0xff293d51;
        android.graphics.drawable.GradientDrawable shape = new android.graphics.drawable.GradientDrawable();
        shape.setColor(color);
        shape.setCornerRadius(6 * getResources().getDisplayMetrics().density);
        label.setBackground(new android.graphics.drawable.RippleDrawable(
                android.content.res.ColorStateList.valueOf(0x55ffffff), shape, null));
        label.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                if (!active || !wantKeyboard) return;
                Editable e = editor.getText();
                if ("Done".equals(action)) done();
                else if ("Hide".equals(action)) setGameKeyboard(false);
                else if ("Shift".equals(action)) {caps = !caps; fillPad();}
                else if ("Symbols".equals(action)) {digits = !digits; fillPad();}
                else if ("Delete".equals(action)) {
                    if (e.length() > 0) e.delete(e.length() - 1, e.length());
                    else postKey(8,8);
                } else {
                    e.append("Space".equals(action) ? " " : action);
                    editor.setSelection(e.length());
                }
            }
        });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, weight);
        int gap = Math.max(1, Math.round(1.5f * getResources().getDisplayMetrics().density));
        lp.setMargins(gap, gap, gap, gap);
        row.addView(label, lp);
    }
    private LinearLayout padRow() {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setBaselineAligned(false);
        padContent.addView(row, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        return row;
    }
    private void fillPad() {
        padContent.removeAllViews();
        String[] lines = digits ? new String[]{"1234567890", "-/:;()$&@", ".,?!'_+"}
                               : new String[]{"qwertyuiop", "asdfghjkl", "zxcvbnm"};
        for (int r = 0; r < lines.length; ++r) {
            LinearLayout row = padRow();
            if (r == 2) addPadKey(row, digits ? "ABC" : (caps ? "abc" : "ABC"),
                    digits ? "Symbols" : "Shift", 1.5f);
            for (int i = 0; i < lines[r].length(); ++i) {
                String c = lines[r].substring(i, i+1);
                if (caps) c = c.toUpperCase(java.util.Locale.ROOT);
                addPadKey(row, c, c, 1);
            }
            if (r == 2) addPadKey(row, "\u232b", "Delete", 1.5f);
        }
        LinearLayout row = padRow();
        addPadKey(row, digits ? "ABC" : "123", "Symbols", 1.5f);
        addPadKey(row, "Hide", "Hide", 1.5f);
        addPadKey(row, "Space", "Space", 4);
        addPadKey(row, "Done", "Done", 2);
        hidePointer(padContent);
    }
    private void showPad() {
        View decor = getWindow().getDecorView();
        int width = decor.getWidth(), height = decor.getHeight();
        if (width <= 0 || height <= 0) return;
        padContent = new LinearLayout(this);
        padContent.setOrientation(LinearLayout.VERTICAL);
        padContent.setBackgroundColor(0xff122130);
        caps = digits = false;
        fillPad();
        keypad = new PopupWindow(padContent, width, Math.round(height * 0.445f), false);
        keypad.setOutsideTouchable(false);
        keypad.setInputMethodMode(PopupWindow.INPUT_METHOD_NEEDED);
        keypad.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING);
        keypad.setAnimationStyle(0);
        try {
            keypad.showAtLocation(decor, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL, 0, 0);
            hidePointer(padContent.getRootView());
        } catch (WindowManager.BadTokenException closed) {
            dismissPad();
        }
    }

    @Override protected void onDestroy() {
        if (editor != null) {
            editor.removeCallbacks(checkIme);
            editor.removeCallbacks(showKeyboard);
        }
        dismissPad();
        super.onDestroy();
    }

    private final class GameEditor extends EditText {
        GameEditor(Context context) { super(context); }
        // Editable TextView may resolve an I-beam even after setPointerIcon(TYPE_NULL).
        // The game draws its own caret. Suppress only the in-app mouse pointer.
        @Override public PointerIcon onResolvePointerIcon(android.view.MotionEvent event, int pointerIndex) {
            return PointerIcon.getSystemIcon(getContext(), PointerIcon.TYPE_NULL);
        }
        @Override public InputConnection onCreateInputConnection(EditorInfo info) {
            InputConnection base = super.onCreateInputConnection(info);
            if (base == null) return null;
            return new InputConnectionWrapper(base, false) {
                @Override public boolean deleteSurroundingText(int before, int after) {
                    if (active && before > 0 && length() == 0) {
                        // The original field may already contain a saved name.
                        postKey(8, 8);
                        return true;
                    }
                    return super.deleteSurroundingText(before, after);
                }
                @Override public boolean deleteSurroundingTextInCodePoints(int before, int after) {
                    if (active && before > 0 && length() == 0) {
                        postKey(8, 8);
                        return true;
                    }
                    return super.deleteSurroundingTextInCodePoints(before, after);
                }
            };
        }
        @Override public boolean onKeyDown(int key, KeyEvent event) {
            if (active && key == KeyEvent.KEYCODE_DEL && length() == 0) {
                postKey(8,8);
                return true;
            }
            if (active && (key == KeyEvent.KEYCODE_ENTER || key == KeyEvent.KEYCODE_NUMPAD_ENTER)) {
                done();
                return true;
            }
            return super.onKeyDown(key, event);
        }
    }
}
