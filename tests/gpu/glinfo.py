import ctypes as c, ctypes.util
x = c.CDLL('libX11.so.6'); egl = c.CDLL('libEGL.so.1')
x.XOpenDisplay.restype = c.c_void_p
egl.eglGetDisplay.restype = c.c_void_p; egl.eglGetDisplay.argtypes = [c.c_void_p]
egl.eglInitialize.argtypes = [c.c_void_p, c.c_void_p, c.c_void_p]
egl.eglChooseConfig.argtypes = [c.c_void_p, c.c_void_p, c.c_void_p, c.c_int, c.c_void_p]
egl.eglCreateContext.restype = c.c_void_p; egl.eglCreateContext.argtypes = [c.c_void_p]*3 + [c.c_void_p]
egl.eglCreatePbufferSurface.restype = c.c_void_p; egl.eglCreatePbufferSurface.argtypes = [c.c_void_p]*3
egl.eglMakeCurrent.argtypes = [c.c_void_p]*4
egl.eglGetProcAddress.restype = c.c_void_p; egl.eglGetProcAddress.argtypes = [c.c_char_p]
d = egl.eglGetDisplay(x.XOpenDisplay(None))
maj, mnr = c.c_int(), c.c_int()
if not egl.eglInitialize(d, c.byref(maj), c.byref(mnr)): raise SystemExit('EGL could not start on this display')
def arr(*v): return (c.c_int*len(v))(*v)
cfg, n = c.c_void_p(), c.c_int()
egl.eglBindAPI(0x30A0)                                   # OpenGL ES
egl.eglChooseConfig(d, arr(0x3033, 1, 0x3040, 4, 0x3038), c.byref(cfg), 1, c.byref(n))
ctx = egl.eglCreateContext(d, cfg, None, arr(0x3098, 2, 0x3038))
surf = egl.eglCreatePbufferSurface(d, cfg, arr(0x3057, 16, 0x3056, 16, 0x3038))
egl.eglMakeCurrent(d, surf, surf, ctx)
get = c.CFUNCTYPE(c.c_char_p, c.c_uint)(egl.eglGetProcAddress(b'glGetString'))
for name, key in (('vendor', 0x1F00), ('renderer', 0x1F01), ('version', 0x1F02)):
    v = get(key); print(f'{name:9s}', v.decode() if v else None)
