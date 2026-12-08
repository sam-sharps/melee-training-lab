/* Included in the native GameCube adapter reader; the caller holds SDL's
 * joystick lock and the raw adapter remains exclusive to the active game. */
#ifdef _WIN32
static SDL_hid_device* lab_open_pad_path(const char* path)
{
    SDL_hid_device* pad = SDL_hid_open_path(path);
    if (!pad) return NULL;
    const SDL_hid_device_info* device = SDL_hid_get_device_info(pad);
    if (device && device->vendor_id == GC_VID && device->product_id == GC_PID) return pad;
    SDL_hid_close(pad);
    return NULL;
}
#endif

static SDL_hid_device* lab_open_pad(Uint32 changes, bool* attached)
{
    SDL_hid_device* pad = NULL;
#ifdef _WIN32
    static char* last_path;
    static Uint32 last_changes;
    const bool training = SDL_getenv("MELEE_LAB_DIR") != NULL;
    if (training && last_path) {
        if (changes == last_changes) pad = lab_open_pad_path(last_path);
        if (pad) {
            *attached = true;
            pc_log_line("GC adapter: reopened WUP-028 at its saved USB path");
            return pad;
        }
        SDL_free(last_path);
        last_path = NULL;
    }
#endif
    SDL_hid_device_info* devices = SDL_hid_enumerate(GC_VID, GC_PID);
    *attached = devices != NULL;
#ifdef _WIN32
    if (training) {
        for (SDL_hid_device_info* device = devices; device && !pad; device = device->next) {
            if (!device->path) continue;
            pad = lab_open_pad_path(device->path);
            if (pad) {
                last_path = SDL_strdup(device->path);
                last_changes = changes;
            }
        }
    }
#endif
    /* Keep the driver's original ID-based lookup for devices that cannot
     * supply a reusable path. A changed device list always rediscovers it. */
    if (!pad && devices) pad = SDL_hid_open(GC_VID, GC_PID, NULL);
    SDL_hid_free_enumeration(devices);
    return pad;
}
