#pragma once
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace bhd {
// OpenGL 2.1 compatibility path for systems without Vulkan. The CPU draws
// world geometry, effects and the HUD. The GPU filters and scales the image.
// Resolve every entry point at runtime so software builds need no GL loader.
class GLPresenter {
    struct Context {
        SDL_GLContext handle;
        explicit Context(SDL_Window *window) : handle(SDL_GL_CreateContext(window)) {
            if (!handle)
                throw std::runtime_error(SDL_GetError());
        }
        ~Context() { SDL_GL_DestroyContext(handle); }
        Context(const Context &) = delete;
        Context &operator=(const Context &) = delete;
    };
    SDL_Window *window;
    Context context;
    template <class T> static T load(const char *name) {
        SDL_FunctionPointer fn = SDL_GL_GetProcAddress(name);
        if (!fn)
            throw std::runtime_error(std::string("Missing OpenGL entry point ") + name);
        T typed;
        static_assert(sizeof(typed) == sizeof(fn));
        std::memcpy(&typed, &fn, sizeof(fn));
        return typed;
    }

    decltype(&glGetIntegerv) getInteger = load<decltype(&glGetIntegerv)>("glGetIntegerv");
    decltype(&glGetString) getString = load<decltype(&glGetString)>("glGetString");
    decltype(&glGetError) error = load<decltype(&glGetError)>("glGetError");
    decltype(&glGenTextures) genTextures = load<decltype(&glGenTextures)>("glGenTextures");
    decltype(&glBindTexture) bindTexture = load<decltype(&glBindTexture)>("glBindTexture");
    decltype(&glTexParameteri) parameter = load<decltype(&glTexParameteri)>("glTexParameteri");
    decltype(&glTexImage2D) allocate = load<decltype(&glTexImage2D)>("glTexImage2D");
    decltype(&glTexSubImage2D) upload = load<decltype(&glTexSubImage2D)>("glTexSubImage2D");
    decltype(&glViewport) viewport = load<decltype(&glViewport)>("glViewport");
    decltype(&glDrawArrays) drawArrays = load<decltype(&glDrawArrays)>("glDrawArrays");
    decltype(&glFinish) wait = load<decltype(&glFinish)>("glFinish");
    PFNGLUNIFORM2FPROC set2 = load<PFNGLUNIFORM2FPROC>("glUniform2f");
    PFNGLUNIFORM1IPROC set1 = load<PFNGLUNIFORM1IPROC>("glUniform1i");
    GLuint texture = 0;
    GLint texel = -1, enhanced = -1, limit = 0;
    int width = 0, height = 0;

    static GLuint shader(GLenum kind, const char *text) {
        const auto id = load<PFNGLCREATESHADERPROC>("glCreateShader")(kind);
        load<PFNGLSHADERSOURCEPROC>("glShaderSource")(id, 1, &text, nullptr);
        load<PFNGLCOMPILESHADERPROC>("glCompileShader")(id);
        GLint ok = 0;
        load<PFNGLGETSHADERIVPROC>("glGetShaderiv")(id, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024]{};
            load<PFNGLGETSHADERINFOLOGPROC>("glGetShaderInfoLog")(id, sizeof(log), nullptr, log);
            throw std::runtime_error(std::string("GLSL compile error: ") + log);
        }
        return id;
    }
    void pipeline() {
        const auto vs = shader(GL_VERTEX_SHADER, R"glsl(#version 120
attribute vec2 position;
varying vec2 uv;
void main() {
    gl_Position = vec4(position,0.0,1.0);
    uv = position * vec2(0.5,-0.5) + 0.5;
}
)glsl");
        const auto fs = shader(GL_FRAGMENT_SHADER, R"glsl(#version 120
uniform sampler2D image;
uniform vec2 texel;
uniform bool enhanced;
varying vec2 uv;
void main() {
    vec4 p = texture2D(image,uv);
    gl_FragColor = vec4(p.rgb,1.0);
    // HUD pixels carry an alpha marker. Never sharpen text.
    if (!enhanced || p.a > 0.5) return;
    vec2 dx = vec2(texel.x,0.0);
    vec2 dy = vec2(0.0,texel.y);
    vec3 a = texture2D(image,uv-dx).rgb;
    vec3 b = texture2D(image,uv+dx).rgb;
    vec3 c = texture2D(image,uv-dy).rgb;
    vec3 d = texture2D(image,uv+dy).rgb;
    vec3 lo = min(p.rgb,min(min(a,b),min(c,d)));
    vec3 hi = max(p.rgb,max(max(a,b),max(c,d)));
    vec3 span = hi-lo;
    float contrast = max(span.r,max(span.g,span.b));
    if (contrast > 0.18) {
        const vec3 luma = vec3(0.299,0.587,0.114);
        vec2 normal = vec2(dot(a-b,luma),dot(c-d,luma));
        float gradient = length(normal);
        if (gradient > 0.14 && min(abs(normal.x),abs(normal.y)) > 0.05) {
            vec2 along = vec2(normal.y,-normal.x) * texel * (0.65 / gradient);
            vec4 left = texture2D(image,uv-along);
            vec4 right = texture2D(image,uv+along);
            if (max(left.a,right.a) < 0.01)
                gl_FragColor.rgb = mix(p.rgb,clamp(0.5*(left.rgb+right.rgb),lo,hi),0.65);
            return;
        }
    }
    float gain = 0.45 * (1.0-smoothstep(0.10,0.24,contrast));
    gl_FragColor.rgb = clamp(p.rgb+gain*(p.rgb-0.25*(a+b+c+d)),lo,hi);
}
)glsl");
        const auto program = load<PFNGLCREATEPROGRAMPROC>("glCreateProgram")();
        const auto attach = load<PFNGLATTACHSHADERPROC>("glAttachShader");
        attach(program, vs);
        attach(program, fs);
        load<PFNGLBINDATTRIBLOCATIONPROC>("glBindAttribLocation")(program, 0, "position");
        load<PFNGLLINKPROGRAMPROC>("glLinkProgram")(program);
        GLint ok = 0;
        load<PFNGLGETPROGRAMIVPROC>("glGetProgramiv")(program, GL_LINK_STATUS, &ok);
        if (!ok)
            throw std::runtime_error("Cannot link OpenGL presentation shaders");
        load<PFNGLUSEPROGRAMPROC>("glUseProgram")(program);
        const auto uniform = load<PFNGLGETUNIFORMLOCATIONPROC>("glGetUniformLocation");
        set1(uniform(program, "image"), 0);
        texel = uniform(program, "texel");
        enhanced = uniform(program, "enhanced");
        static constexpr GLfloat quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
        load<PFNGLVERTEXATTRIBPOINTERPROC>("glVertexAttribPointer")(0, 2, GL_FLOAT, GL_FALSE, 0, quad);
        load<PFNGLENABLEVERTEXATTRIBARRAYPROC>("glEnableVertexAttribArray")(0);
    }

  public:
    static void configure() {
        SDL_GL_ResetAttributes();
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    }
    explicit GLPresenter(SDL_Window *target) : window(target), context(target) {
        // Context owns its objects for the lifetime of this single window.
        (void)error();
        pipeline();
        getInteger(GL_MAX_TEXTURE_SIZE, &limit);
        genTextures(1, &texture);
        bindTexture(GL_TEXTURE_2D, texture);
        parameter(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        parameter(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        parameter(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        parameter(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (limit < 256 || error() != GL_NO_ERROR)
            throw std::runtime_error("OpenGL setup failed");
        const auto *sync = SDL_getenv("BHD_GL_VSYNC");
        autoSync = !sync || !*sync;
        SDL_GL_SetSwapInterval(sync && std::strcmp(sync, "0") == 0 ? 0 : 1);
        std::fprintf(stderr, "%s OpenGL presentation (CPU scene), %s, %s\n", SDL_GetCurrentVideoDriver(),
                     reinterpret_cast<const char *>(getString(GL_VERSION)),
                     reinterpret_cast<const char *>(getString(GL_RENDERER)));
    }
    void finishMenu() { wait(); }
    bool render(const uint32_t *pixels, int w, int h, bool filter) {
        int dw = 0, dh = 0;
        if (!SDL_GetWindowSizeInPixels(window, &dw, &dh))
            throw std::runtime_error(SDL_GetError());
        if (dw < 1 || dh < 1 || w < 1 || h < 1)
            return false;
        // Older cards may expose a smaller texture than a modern display.
        if (w > limit || h > limit) {
            int tw = std::min(w, limit), th = std::min(h, limit);
            reducedPixels.resize(size_t(tw) * th);
            for (int y = 0; y < th; ++y)
                for (int x = 0; x < tw; ++x)
                    reducedPixels[size_t(y) * tw + x] = pixels[size_t(y) * h / th * w + size_t(x) * w / tw];
            pixels = reducedPixels.data();
            w = tw;
            h = th;
        }
        if (width != w || height != h) {
            allocate(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
            width = w;
            height = h;
        }
        upload(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
        viewport(0, 0, dw, dh);
        set2(texel, 1.f / float(w), 1.f / float(h));
        set1(enhanced, filter ? 1 : 0);
        drawArrays(GL_TRIANGLE_STRIP, 0, 4);
        if (error() != GL_NO_ERROR)
            throw std::runtime_error("OpenGL frame failed");
        return true;
    }
    void draw(const uint32_t *pixels, int w, int h, bool filter) {
        if (!render(pixels, w, h, filter)) return;
        auto before = SDL_GetTicks();
        if (!SDL_GL_SwapWindow(window)) throw std::runtime_error(SDL_GetError());
        // Some virtual X displays wait a full second per swap. Time only
        // the swap itself, excluding CPU scene work and menu idle time.
        if (autoSync) {
            stalls = SDL_GetTicks() - before > 250 ? stalls + 1 : 0;
            if (stalls == 2) {
                autoSync = false;
                if (SDL_GL_SetSwapInterval(0))
                    std::fprintf(stderr, "OpenGL sync disabled after two stalled swaps\n");
            }
        }
    }

  private:
    bool autoSync = true;
    int stalls = 0;
    std::vector<uint32_t> reducedPixels;
};
} // namespace bhd
