"""Host a native training renderer inside the desktop trainer."""

import ctypes
import sys
from ctypes import wintypes


def game_view_size(width, height):
    """Size of the centered 4:3 game surface, shared by paused and live frames."""
    return max(1, min(width, height * 4 // 3)), max(1, min(height, width * 3 // 4))


class WindowsViewport:
    """Manage a native renderer's hidden parking window and its SDL child."""

    def __init__(self, pid, parent):
        self.pid = pid
        self.parent = parent.winfo_id()
        self.handle = self.renderer = None
        self.fitted = None
        self.windows = ctypes.WinDLL("user32", use_last_error=True)
        self.callback_type = ctypes.WINFUNCTYPE(
            wintypes.BOOL, wintypes.HWND, wintypes.LPARAM
        )
        w = self.windows
        signatures = {
            "EnumWindows": (wintypes.BOOL, [self.callback_type, wintypes.LPARAM]),
            "EnumChildWindows": (
                wintypes.BOOL,
                [wintypes.HWND, self.callback_type, wintypes.LPARAM],
            ),
            "GetWindowThreadProcessId": (
                wintypes.DWORD,
                [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)],
            ),
            "GetWindowTextW": (
                ctypes.c_int,
                [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int],
            ),
            "GetClassNameW": (
                ctypes.c_int,
                [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int],
            ),
            "GetWindowLongW": (ctypes.c_long, [wintypes.HWND, ctypes.c_int]),
            "SetWindowLongW": (
                ctypes.c_long,
                [wintypes.HWND, ctypes.c_int, ctypes.c_long],
            ),
            "GetParent": (wintypes.HWND, [wintypes.HWND]),
            "SetParent": (wintypes.HWND, [wintypes.HWND, wintypes.HWND]),
            "SetWindowPos": (
                wintypes.BOOL,
                [
                    wintypes.HWND,
                    wintypes.HWND,
                    ctypes.c_int,
                    ctypes.c_int,
                    ctypes.c_int,
                    ctypes.c_int,
                    wintypes.UINT,
                ],
            ),
            "EnableWindow": (wintypes.BOOL, [wintypes.HWND, wintypes.BOOL]),
            "ShowWindow": (wintypes.BOOL, [wintypes.HWND, ctypes.c_int]),
            "ShowWindowAsync": (wintypes.BOOL, [wintypes.HWND, ctypes.c_int]),
            "SetPropW": (
                wintypes.BOOL,
                [wintypes.HWND, wintypes.LPCWSTR, wintypes.HANDLE],
            ),
            "RemovePropW": (wintypes.HANDLE, [wintypes.HWND, wintypes.LPCWSTR]),
            "IsWindowVisible": (wintypes.BOOL, [wintypes.HWND]),
        }
        for name, (result, args) in signatures.items():
            function = getattr(w, name)
            function.restype, function.argtypes = result, args

    def _ours(self, hwnd):
        if not hwnd:
            return False
        pid = wintypes.DWORD()
        self.windows.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        return pid.value == self.pid

    def attach(self):
        w = self.windows
        if not self._ours(self.handle):
            self.handle = self.renderer = None
            self.fitted = None

            def find_surface(hwnd, unused):
                if self._ours(hwnd):
                    title = ctypes.create_unicode_buffer(64)
                    w.GetWindowTextW(hwnd, title, len(title))
                    if title.value == "Melee Training Lab Surface":
                        self.handle = hwnd
                        return False
                return True

            finder = self.callback_type(find_surface)
            w.EnumWindows(finder, 0)
            if not self.handle:
                w.EnumChildWindows(self.parent, finder, 0)
            if not self.handle:
                return False
        if not self._ours(self.renderer):
            self.renderer = None
            self.fitted = None

            def find_renderer(hwnd, unused):
                if self._ours(hwnd):
                    name = ctypes.create_unicode_buffer(64)
                    w.GetClassNameW(hwnd, name, len(name))
                    if name.value.upper().startswith("SDL"):
                        self.renderer = hwnd
                        return False
                return True

            w.EnumChildWindows(self.handle, self.callback_type(find_renderer), 0)
            if not self.renderer:
                return False
        if w.GetParent(self.handle) == self.parent:
            return True
        self.hide()
        style = w.GetWindowLongW(self.handle, -16)
        w.SetWindowLongW(self.handle, -16, (style & ~0x80000000) | 0x40000000)
        w.SetParent(self.handle, self.parent)
        if w.GetParent(self.handle) != self.parent:
            raise OSError(
                ctypes.get_last_error(),
                "Windows could not embed the game in its viewport.",
            )
        # Background GameCube input is supplied by the engine's adapter reader.
        # Keep mouse and keyboard focus with the application's transport controls.
        w.EnableWindow(self.handle, False)
        return True

    def fit(self, width, height):
        if not self._ours(self.handle) or not self._ours(self.renderer):
            return
        if self.fitted == (width, height):
            return
        view_w, view_h = game_view_size(width, height)
        flags = 0x0010 | 0x0004  # SWP_NOACTIVATE | SWP_NOZORDER
        parent_sized = self.windows.SetWindowPos(
            self.handle,
            None,
            (width - view_w) // 2,
            (height - view_h) // 2,
            view_w,
            view_h,
            flags,
        )
        child_sized = self.windows.SetWindowPos(self.renderer, None, 0, 0, view_w, view_h, flags)
        if parent_sized and child_sized:
            self.fitted = (width, height)

    def show(self, frame=None):
        # The Windows renderer releases this request at a complete presentation boundary.
        if (
            self._ours(self.handle)
            and self.windows.GetParent(self.handle) == self.parent
        ):
            self.windows.SetPropW(self.handle, "MeleeTrainingLab.Show", 1)

    def hide(self, *, wait=True):
        if self._ours(self.handle):
            self.windows.RemovePropW(self.handle, "MeleeTrainingLab.Show")
            hide_window = self.windows.ShowWindow if wait else self.windows.ShowWindowAsync
            hide_window(self.handle, 0)  # SW_HIDE

    def detach(self):
        if self._ours(self.handle):
            self.fitted = None
            self.hide()
            self.windows.SetParent(self.handle, None)
            style = self.windows.GetWindowLongW(self.handle, -16)
            self.windows.SetWindowLongW(
                self.handle, -16, (style & ~0x40000000) | 0x80000000
            )

    def visible(self):
        return bool(
            self._ours(self.handle) and self.windows.IsWindowVisible(self.handle)
        )

    def _unobscured(self):
        """Allow visible-surface capture only while the whole client belongs to the preview."""
        w, hwnd = self.windows, self.handle
        w.GetPropW.argtypes, w.GetPropW.restype = [wintypes.HWND, wintypes.LPCWSTR], wintypes.HANDLE
        if w.GetPropW(self.parent, "MeleeTrainingLab.InputOverlay"):
            # Controller pictures are sibling HWNDs painted over the game.
            # A screen capture would permanently burn them into a replay thumbnail.
            return False
        w.GetAncestor.argtypes, w.GetAncestor.restype = (
            [wintypes.HWND, wintypes.UINT],
            wintypes.HWND,
        )
        w.IsWindowVisible.argtypes = [wintypes.HWND]
        w.IsIconic.argtypes = [wintypes.HWND]
        w.GetWindowRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]
        root = w.GetAncestor(hwnd, 2)
        if not root or not w.IsWindowVisible(hwnd) or w.IsIconic(root):
            return False
        bounds = wintypes.RECT()
        if not w.GetWindowRect(hwnd, ctypes.byref(bounds)):
            return False
        # Only sample the visible application while it is in the foreground.
        # DWM retains invisible, cloaked app windows in the top-level Z order.
        w.GetForegroundWindow.restype = wintypes.HWND
        if w.GetForegroundWindow() != root:
            return False
        dwm = ctypes.WinDLL("dwmapi")
        dwm.DwmGetWindowAttribute.argtypes = [
            wintypes.HWND,
            wintypes.DWORD,
            ctypes.c_void_p,
            wintypes.DWORD,
        ]
        visible = False

        def visit(other, _):
            nonlocal visible
            if other == root:
                visible = True
                return False
            if w.IsWindowVisible(other) and not w.IsIconic(other):
                cloaked = wintypes.DWORD()
                dwm.DwmGetWindowAttribute(
                    other, 14, ctypes.byref(cloaked), ctypes.sizeof(cloaked)
                )
                box = wintypes.RECT()
                if (
                    not cloaked.value
                    and w.GetWindowRect(other, ctypes.byref(box))
                    and (
                        max(bounds.left, box.left) < min(bounds.right, box.right)
                        and max(bounds.top, box.top) < min(bounds.bottom, box.bottom)
                    )
                ):
                    return False
            return True

        w.EnumWindows(self.callback_type(visit), 0)
        if not visible:
            return False
        # Disabled embedded children may hit-test to their owning canvas.
        w.WindowFromPoint.argtypes, w.WindowFromPoint.restype = (
            [wintypes.POINT],
            wintypes.HWND,
        )
        allowed = {hwnd, self.parent, self.renderer}
        for fx in (0.01, 0.25, 0.5, 0.75, 0.99):
            for fy in (0.01, 0.25, 0.5, 0.75, 0.99):
                point = wintypes.POINT(
                    int(bounds.left + (bounds.right - bounds.left) * fx),
                    int(bounds.top + (bounds.bottom - bounds.top) * fy),
                )
                if w.WindowFromPoint(point) not in allowed:
                    return False
        return True

    def still(self):
        """Capture this native window alone into a portable RGB image."""
        from ctypes import byref, c_int, c_void_p
        import struct

        hwnd = self.handle
        rect = wintypes.RECT()
        w = self.windows
        w.GetClientRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]
        if not hwnd or not w.GetClientRect(hwnd, byref(rect)):
            return None
        width, height = rect.right, rect.bottom
        if width < 4 or height < 4:
            return None
        g = ctypes.WinDLL("gdi32", use_last_error=True)
        w.GetDC.argtypes, w.GetDC.restype = [wintypes.HWND], c_void_p
        w.ReleaseDC.argtypes = [wintypes.HWND, c_void_p]
        if not self._unobscured():
            return None
        for name, result, arguments in (
            ("CreateCompatibleDC", c_void_p, [c_void_p]),
            ("CreateCompatibleBitmap", c_void_p, [c_void_p, c_int, c_int]),
            ("SelectObject", c_void_p, [c_void_p, c_void_p]),
            ("DeleteObject", c_int, [c_void_p]),
            ("DeleteDC", c_int, [c_void_p]),
            (
                "BitBlt",
                c_int,
                [
                    c_void_p,
                    c_int,
                    c_int,
                    c_int,
                    c_int,
                    c_void_p,
                    c_int,
                    c_int,
                    wintypes.DWORD,
                ],
            ),
            (
                "GetDIBits",
                c_int,
                [
                    c_void_p,
                    c_void_p,
                    wintypes.UINT,
                    wintypes.UINT,
                    c_void_p,
                    c_void_p,
                    wintypes.UINT,
                ],
            ),
        ):
            proc = getattr(g, name)
            proc.restype, proc.argtypes = result, arguments
        bounds = wintypes.RECT()
        if not w.GetWindowRect(hwnd, ctypes.byref(bounds)):
            return None
        display = w.GetDC(None)
        memory = g.CreateCompatibleDC(display)
        bitmap = g.CreateCompatibleBitmap(display, width, height)
        prior = g.SelectObject(memory, bitmap)
        try:
            painted = g.BitBlt(
                memory,
                0,
                0,
                width,
                height,
                display,
                bounds.left,
                bounds.top,
                0x00CC0020,
            )
            g.SelectObject(memory, prior)
            if not painted or not self._unobscured():
                return None
            header = ctypes.create_string_buffer(
                struct.pack("<IiiHHIIiiII", 40, width, -height, 1, 32, 0, 0, 0, 0, 0, 0)
            )
            buf = ctypes.create_string_buffer(width * height * 4)
            if g.GetDIBits(memory, bitmap, 0, height, buf, header, 0) != height:
                return None
            pixels = buf.raw
            visited = {pixels[i : i + 3] for i in range(0, len(pixels) - 3, 4 * 97)}
            if len(visited) < 24:
                return None
            rgb = bytearray(width * height * 3)
            rgb[0::3], rgb[1::3], rgb[2::3] = pixels[2::4], pixels[1::4], pixels[0::4]
            return f"P6\n{width} {height}\n255\n".encode("ascii") + rgb
        finally:
            g.SelectObject(memory, prior)
            g.DeleteObject(bitmap)
            g.DeleteDC(memory)
            w.ReleaseDC(None, display)


if sys.platform == "darwin":
    from mac_viewport import MacViewport as NativeViewport
else:
    NativeViewport = WindowsViewport
