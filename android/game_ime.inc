// Include after the forward declaration of win32_post_input, before on_keyboard.
// Named JNI export used by org.popcap.bridge.GameActivity (libgame.so).
JNIEXPORT void JNICALL
Java_org_popcap_bridge_GameActivity_postKey(JNIEnv *env, jclass cls, jint vk, jint ch) {
    (void)env; (void)cls;
    if (vk <= 0 || vk > 255 || ch < 0 || ch > 255) return;
    win32_post_input(0x0100u, (uint32_t)vk, 1u);
    if (ch) win32_post_input(0x0102u, (uint32_t)ch, 1u);
    win32_post_input(0x0101u, (uint32_t)vk, 0xC0000001u);
}

// This must run on the UI thread, not the emulated game's thread.
// Fall back to the stock NativeActivity keyboard path if there is no bridge.
static bool game_ime_request(JNIEnv *env, jobject activity, bool show) {
    if (!env || !activity || (*env)->ExceptionCheck(env)) return false;
    jclass type = (*env)->GetObjectClass(env, activity);
    jmethodID method = type ? (*env)->GetMethodID(env, type, "setGameKeyboard", "(Z)V") : NULL;
    if (method && !(*env)->ExceptionCheck(env))
        (*env)->CallVoidMethod(env, activity, method, show ? JNI_TRUE : JNI_FALSE);
    bool ok = method && !(*env)->ExceptionCheck(env);
    if (!ok && (*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    if (type) (*env)->DeleteLocalRef(env, type);
    return ok;
}
