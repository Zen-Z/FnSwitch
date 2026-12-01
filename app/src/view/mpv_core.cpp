//
// Created by fang on 2022/8/12.
//

#include "view/mpv_core.hpp"
#include "view/subtitle_renderer.hpp"
#include "api/http.hpp"
#include "utils/config.hpp"
#include "utils/misc.hpp"
#include <fmt/ranges.h>
#include <filesystem>
#include <utility>
#include <unistd.h>

static inline void check_error(int status) {
    if (status < 0) brls::Logger::error("MPV ERROR => {}", mpv_error_string(status));
}

#ifndef MPV_SW_RENDER
#ifdef BOREALIS_USE_D3D11
#include <borealis/platforms/driver/d3d11.hpp>
extern std::unique_ptr<brls::D3D11Context> D3D11_CONTEXT;
#elif defined(BOREALIS_USE_DEKO3D)
#include <borealis/platforms/switch/switch_video.hpp>
#elif defined(BOREALIS_USE_GXM)
#include <borealis/platforms/psv/psv_video.hpp>
#include <borealis/extern/nanovg/nanovg_gxm.h>
#else
#ifdef __SDL2__
#include <SDL2/SDL.h>
#else
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#if defined(__PS4__) || defined(__PSV__) || defined(__SWITCH__) || defined(ANDROID)
#elif defined(__linux__)
#define GLFW_EXPOSE_NATIVE_X11
#define GLFW_EXPOSE_NATIVE_WAYLAND
#include <GLFW/glfw3native.h>
#endif
#endif
static void *get_proc_address(void *unused, const char *name) {
#ifdef __SDL2__
    SDL_GL_GetCurrentContext();
    return (void *)SDL_GL_GetProcAddress(name);
#else
    glfwGetCurrentContext();
    return (void *)glfwGetProcAddress(name);
#endif
}
#endif
#endif

#ifdef ANDROID
#include <jni.h>
extern "C" {
#include <libavcodec/jni.h>
}
static JavaVM *g_vm;
static jobject surface;

static int64_t getNativeSurface() {
    int64_t ptr = 0;
    JNIEnv *env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
    if (!env) return ptr;
    jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
    jclass cls = env->GetObjectClass(activity);
    jmethodID jmethod = env->GetStaticMethodID(cls, "getMpvSurface", "()Landroid/view/Surface;");
    jobject surface_ = env->CallStaticObjectMethod(cls, jmethod);
    if (surface_ != nullptr) {
        if (surface) env->DeleteGlobalRef(surface);  // 避免 restart() 时泄漏
        surface = env->NewGlobalRef(surface_);
        ptr = (int64_t)(intptr_t)surface;
        env->DeleteLocalRef(surface_);
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return ptr;
}

static void deleteSurfaceObj() {
    auto env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
    if (surface) env->DeleteGlobalRef(surface);
    surface = nullptr;
}
#endif

#ifdef MPV_USE_FB
#if defined(USE_GLES2)
#define SHADER_VERSION "#version 100\n"
#define SHADER_PRECISION "precision mediump float;\n"
#elif defined(USE_GLES3)
#define SHADER_VERSION "#version 300 es\n"
#define SHADER_PRECISION "precision mediump float;\n"
#else
#define SHADER_VERSION "#version 150 core\n"
#define SHADER_PRECISION ""
#endif

static const char *vertexShaderSource = SHADER_VERSION
#ifdef USE_GLES2
    "attribute vec3 aPos;\n"
    "attribute vec2 aTexCoord;\n"
    "varying vec2 TexCoord;\n"
#else
    "in vec3 aPos;\n"
    "in vec2 aTexCoord;\n"
    "out vec2 TexCoord;\n"
#endif
    "void main()\n"
    "{\n"
    "   gl_Position = vec4(aPos, 1.0);\n"
    "   TexCoord = aTexCoord;\n"
    "}\0";

static const char *fragmentShaderSource = SHADER_VERSION SHADER_PRECISION
#ifdef USE_GLES2
    "varying vec2 TexCoord;\n"
#else
    "in vec2 TexCoord;\n"
    "out vec4 FragColor;\n"
#endif
    "uniform sampler2D ourTexture;\n"
    "uniform float Alpha;\n"
    "void main()\n"
    "{\n"
#ifdef USE_GLES2
    "   gl_FragColor = texture2D(ourTexture, TexCoord);\n"
    "   gl_FragColor.a = Alpha;\n"
#else
    "   FragColor = texture(ourTexture, TexCoord);\n"
    "   FragColor.a = Alpha;\n"
#endif
    "}\n\0";

static GLuint createShader(GLint type, const char *source) {
    GLuint shader = glCreateShader(type);
    int success = 0;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char info[512];
        glGetShaderInfoLog(shader, sizeof(info), nullptr, info);
        brls::Logger::error("MPV Shader compile error: {}", info);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static GLuint linkProgram(GLuint s1, GLuint s2) {
    if (s1 == 0 || s2 == 0) return 0;
    GLuint program = glCreateProgram();
    int success = 0;
    glAttachShader(program, s1);
    glAttachShader(program, s2);
    glLinkProgram(program);
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success) {
        char info[512];
        glGetProgramInfoLog(program, sizeof(info), nullptr, info);
        brls::Logger::error("MPV Shader link error: {}", info);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}
#endif

void MPVCore::on_update(void *self) {
#if defined(MPV_SW_RENDER) || defined(BOREALIS_USE_GXM) || defined(MPV_USE_FB)
    MPVCore *mpv = reinterpret_cast<MPVCore *>(self);
    brls::sync([mpv]() {
        if (!mpv->mpv_context) return;
        uint64_t flags = mpv_render_context_update(mpv->mpv_context);
#if defined(MPV_SW_RENDER) || defined(BOREALIS_USE_GXM)
        // SW/GXM 在回调中直接渲染，必须调用 update()。
        if (flags & MPV_RENDER_UPDATE_FRAME) {
            mpv_render_context_render(mpv->mpv_context, mpv->mpv_params);
            mpv_render_context_report_swap(mpv->mpv_context);
        }
#elif defined(MPV_USE_FB)
        if ((flags & MPV_RENDER_UPDATE_FRAME) && !mpv->video_stopped) {
            mpv_render_context_render(mpv->mpv_context, mpv->mpv_params);
            glBindFramebuffer(GL_FRAMEBUFFER, mpv->default_framebuffer);
            glViewport(0, 0, (GLsizei)brls::Application::windowWidth, (GLsizei)brls::Application::windowHeight);
            mpv_render_context_report_swap(mpv->mpv_context);
        }
#endif
    });
#else
    (void)self;
#endif
}

void MPVCore::on_wakeup(void *self) {
    MPVCore *mpv = reinterpret_cast<MPVCore *>(self);
    brls::sync([mpv]() { mpv->eventMainLoop(); });
}

MPVCore::MPVCore() {
    this->init();
    // Destroy mpv when application exit
    brls::Application::getExitEvent()->subscribe([this]() {
        this->clean();
#ifdef MPV_SW_RENDER
        if (this->pixels) {
            free(this->pixels);
            this->pixels = nullptr;
            this->mpv_params[3].data = nullptr;
        }
#endif
    });
}

void MPVCore::init() {
    std::setlocale(LC_NUMERIC, "C");
#ifdef ANDROID
    auto env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
    if (!env->GetJavaVM(&g_vm) && g_vm) av_jni_set_java_vm(g_vm, NULL);
#endif
    this->mpv = mpv_create();
    if (!mpv) {
        brls::fatal("Error Create mpv Handle");
    }

    auto &conf = AppConfig::instance();
    std::string confDir = conf.configDir();

    // misc
    mpv_set_option_string(mpv, "config", "yes");
    mpv_set_option_string(mpv, "config-dir", confDir.c_str());
    mpv_set_option_string(mpv, "sub-fonts-dir", confDir.c_str());
    mpv_set_option_string(mpv, "watch-later-dir", fmt::format("{}/watch-later", confDir).c_str());
    mpv_set_option_string(mpv, "gpu-shader-cache-dir", fmt::format("{}/cache", confDir).c_str());
    mpv_set_option_string(mpv, "ytdl", "no");
    mpv_set_option_string(mpv, "tls-verify", "no");
    mpv_set_option_string(mpv, "referrer", conf.getUrl().c_str());
    mpv_set_option_string(mpv, "user-agent", HTTP::USER_AGENT.c_str());
    mpv_set_option_string(mpv, "osd-level", "0");
    mpv_set_option_string(mpv, "video-timing-offset", "0.05");
    mpv_set_option_string(mpv, "reset-on-next-file", "speed,pause");
    mpv_set_option_string(mpv, "subs-fallback", SUBS_FALLBACK ? "yes" : "no");
#if defined(__SWITCH__)
    // Switch 上默认关闭 libass 绘制，改由 NanoVG 渲染 sub-text（仅图形字幕临时开启）
    mpv_set_option_string(mpv, "sub-visibility", "no");
#else
    mpv_set_option_string(mpv, "sub-visibility", "yes");
#endif
    mpv_set_option_string(mpv, "sub-ass-override", "scale");
    mpv_set_option_string(mpv, "vo", MPVCore::VO.c_str());
#if defined(__PS4__) || defined(__PSV__) || defined(TRIMUI)
    mpv_set_option_string(mpv, "audio-channels", "stereo");
#elif defined(__SWITCH__)
    mpv_set_option_string(mpv, "ao", "hos");
    mpv_set_option_string(mpv, "audio-channels",
                          MPVCore::AUDIO_CHANNELS == "auto-safe" ? "stereo" : MPVCore::AUDIO_CHANNELS.c_str());
    // 严格音画同步与积极丢帧，防止Switch性能不足时视频队列积压导致音画漂移
    mpv_set_option_string(mpv, "framedrop", "vo");
    mpv_set_option_string(mpv, "video-sync", "audio");
    // 针对 Switch Cortex-A57 弱 CPU 削减 libass 渲染负载
    mpv_set_option_string(mpv, "sub-ass-shaper", "simple");
    mpv_set_option_string(mpv, "sub-ass-vsfilter-blur-compat", "no");
    mpv_set_option_string(mpv, "sub-ass-vsfilter-aspect-compat", "no");
    mpv_set_option_string(mpv, "sub-ass-vsfilter-color-compat", "no");
    mpv_set_option_string(mpv, "blend-subtitles", "no");
    mpv_set_option_string(mpv, "sub-font-provider", "none");
#else
    mpv_set_option_string(mpv, "audio-channels", MPVCore::AUDIO_CHANNELS.c_str());
#endif

    if (MPVCore::LOW_QUALITY) {
        // Less cpu cost
        brls::Logger::info("lavc: skip loop filter and set fast decode");
        mpv_set_option_string(mpv, "vd-lavc-skiploopfilter", "all");
        mpv_set_option_string(mpv, "vd-lavc-fast", "yes");
        if (mpv_client_api_version() > MPV_MAKE_VERSION(2, 1)) {
            mpv_set_option_string(mpv, "profile", "fast");
        }
    }

    if (MPVCore::INMEMORY_CACHE) {
        // cache: 显式开启网络缓存与预读窗口，对齐官方流控并避免 cache=auto 启发式误判 HLS
        brls::Logger::info("set memory cache: {}MB", MPVCore::INMEMORY_CACHE);
        mpv_set_option_string(mpv, "cache", "yes");
        mpv_set_option_string(mpv, "demuxer-max-bytes", fmt::format("{}MiB", MPVCore::INMEMORY_CACHE).c_str());
        mpv_set_option_string(mpv, "demuxer-max-back-bytes", fmt::format("{}MiB", MPVCore::INMEMORY_CACHE / 2).c_str());
        mpv_set_option_string(mpv, "cache-secs", "120");
        mpv_set_option_string(mpv, "demuxer-readahead-secs", "120");
        mpv_set_option_string(mpv, "cache-pause", "yes");
        mpv_set_option_string(mpv, "cache-pause-wait", "1");
    } else {
        mpv_set_option_string(mpv, "cache", "no");
    }
    // FFmpeg 网络断线自动重连（对齐官方 FNTV CategoryPlayer：不加 reconnect_streamed，避免 Range Seek 重连丢偏移）
    mpv_set_option_string(mpv, "stream-lavf-o",
        "rw_timeout=30000000,reconnect=1,reconnect_delay_max=5,reconnect_on_network_error=1,reconnect_on_http_error=5xx");
    // Making the loading process faster
#if defined(__SWITCH__)
    mpv_set_option_string(mpv, "vd-lavc-dr", "no");
    mpv_set_option_string(mpv, "vd-lavc-threads", "4");
    // This should fix random crash, but I don't know why.
    mpv_set_option_string(mpv, "opengl-glfinish", "yes");
    // Set default subfont
    std::string locale = brls::Application::getPlatform()->getLocale();
    if (locale == brls::LOCALE_ZH_HANS)
        mpv_set_option_string(mpv, "sub-font", "nintendo_udsg-r_org_zh-cn_003");
    else if (locale == brls::LOCALE_ZH_HANT)
        mpv_set_option_string(mpv, "sub-font", "nintendo_udjxh-db_zh-tw_003");
    else if (locale == brls::LOCALE_Ko)
        mpv_set_option_string(mpv, "sub-font", "nintendo_udsg-r_ko_003");

    // Check custom subfont file in priority order:
    // 1. sdmc:/switch/FnSwitch/subfont.ttf
    // 2. sdmc:/switch/Switchfin/subfont.ttf (migration fallback)
    std::string fnosSubfont = confDir + "/subfont.ttf";
    std::string legacySubfont = "sdmc:/switch/Switchfin/subfont.ttf";
    if (access(fnosSubfont.c_str(), F_OK) == 0) {
        mpv_set_option_string(mpv, "sub-font-file", fnosSubfont.c_str());
        brls::Logger::info("MPV: using custom subfont: {}", fnosSubfont);
    } else if (access(legacySubfont.c_str(), F_OK) == 0) {
        mpv_set_option_string(mpv, "sub-font-file", legacySubfont.c_str());
        mpv_set_option_string(mpv, "sub-fonts-dir", "sdmc:/switch/Switchfin");
        brls::Logger::info("MPV: using fallback Switchfin subfont: {}", legacySubfont);
    } else if (access("romfs:/font/chinese_fallback.ttf", F_OK) == 0) {
        std::error_code ec;
        std::filesystem::create_directories(confDir, ec);
        FILE* src = fopen("romfs:/font/chinese_fallback.ttf", "rb");
        if (src) {
            FILE* dst = fopen(fnosSubfont.c_str(), "wb");
            if (dst) {
                char buf[16384];
                size_t n = 0;
                while ((n = fread(buf, 1, sizeof(buf), src)) > 0) {
                    fwrite(buf, 1, n, dst);
                }
                fclose(dst);
                mpv_set_option_string(mpv, "sub-font-file", fnosSubfont.c_str());
                brls::Logger::info("MPV: materialized romfs fallback subfont to {}", fnosSubfont);
            } else {
                mpv_set_option_string(mpv, "sub-font-file", "romfs:/font/chinese_fallback.ttf");
                brls::Logger::info("MPV: using romfs fallback subfont directly");
            }
            fclose(src);
        }
    }
#elif defined(__PS4__)
    mpv_set_option_string(mpv, "vd-lavc-threads", "6");
#elif defined(__PSV__)
    mpv_set_option_string(mpv, "vd-lavc-threads", "4");
    mpv_set_option_string(mpv, "fbo-format", "rgba8");
    // Fix vo_wait_frame() cannot be wakeup
    mpv_set_option_string(mpv, "video-latency-hacks", "yes");
#elif defined(ANDROID)
    mpv_set_option_string(mpv, "gpu-context", "android");
    mpv_set_option_string(mpv, "opengl-es", "yes");
#endif

    // hardware decoding
    if (MPVCore::HARDWARE_DEC) {
        mpv_set_option_string(mpv, "hwdec", PLAYER_HWDEC_METHOD.c_str());
        brls::Logger::info("MPV hardware decode: {}", PLAYER_HWDEC_METHOD);
    } else {
        mpv_set_option_string(mpv, "hwdec", "no");
    }

    if (MPVCore::DEBUG) {
        mpv_set_option_string(mpv, "terminal", "yes");
        //  mpv_set_option_string(mpv, "msg-level", "all=no");
        mpv_set_option_string(mpv, "msg-level", "all=v");
    } else if (brls::Application::isDebuggingViewEnabled()) {
        mpv_request_log_messages(mpv, "info");
        mpv_set_option_string(mpv, "log-file", fmt::format("mpv_{}.log", std::time(nullptr)).c_str());
    } else {
        mpv_request_log_messages(mpv, "error");
    }

#if (defined(__APPLE__) || defined(__linux__) || defined(_WIN32)) && !defined(ANDROID)
    if (conf.getItem(AppConfig::SINGLE, false)) {
        mpv_set_option_string(mpv, "input-ipc-server", conf.ipcSocket().c_str());
    }
#endif

    if (mpv_initialize(mpv) < 0) {
        mpv_terminate_destroy(mpv);
        brls::fatal("Could not initialize mpv context");
    }

    this->setAspect(VIDEO_ASPECT);

    // set observe properties
    check_error(mpv_observe_property(mpv, 1, "core-idle", MPV_FORMAT_FLAG));
    check_error(mpv_observe_property(mpv, 2, "pause", MPV_FORMAT_FLAG));
    check_error(mpv_observe_property(mpv, 3, "duration", MPV_FORMAT_INT64));
    check_error(mpv_observe_property(mpv, 4, "playback-time", MPV_FORMAT_DOUBLE));
    check_error(mpv_observe_property(mpv, 5, "cache-speed", MPV_FORMAT_INT64));
    check_error(mpv_observe_property(mpv, 9, "speed", MPV_FORMAT_DOUBLE));
    check_error(mpv_observe_property(mpv, 10, "volume", MPV_FORMAT_INT64));
#if defined(__SWITCH__)
    check_error(mpv_observe_property(mpv, 11, "sub-text", MPV_FORMAT_STRING));
    check_error(mpv_observe_property(mpv, 12, "sid", MPV_FORMAT_INT64));
#endif

#if MPV_CLIENT_API_VERSION >= MPV_MAKE_VERSION(2, 7)
    // 仅在指定渲染器时覆盖 libmpv 默认值（默认按 gpu-next -> gpu 依次尝试）
    bool useGpu = conf.getItem(AppConfig::MPV_RENDER, false);
    const char *renderer = useGpu ? MPV_RENDER_RENDERER_GPU : MPV_RENDER_RENDERER_GPU_NEXT;
#endif
// init renderer params
#ifdef ANDROID
    int64_t wid = getNativeSurface();
    mpv_set_option(mpv, "wid", MPV_FORMAT_INT64, (void *)&wid);
    mpv_set_option_string(mpv, "force-window", "yes");
#elif defined(MPV_SW_RENDER)
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_SW)},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
#elif defined(BOREALIS_USE_D3D11)
    mpv_d3d11_init_params init_params{.device = D3D11_CONTEXT->getDevice()};
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_D3D11)},
        {MPV_RENDER_PARAM_D3D11_INIT_PARAMS, &init_params},
#if MPV_CLIENT_API_VERSION >= MPV_MAKE_VERSION(2, 7)
        {MPV_RENDER_PARAM_RENDERER, const_cast<char *>(renderer)},
#endif
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
#elif defined(BOREALIS_USE_DEKO3D)
    auto videoContext = dynamic_cast<brls::SwitchVideoContext *>(brls::Application::getPlatform()->getVideoContext());
    mpv_deko3d_init_params deko_init_params{videoContext->getDeko3dDevice()};
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_DEKO3D)},
        {MPV_RENDER_PARAM_DEKO3D_INIT_PARAMS, &deko_init_params},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
#elif defined(BOREALIS_USE_GXM)
    auto videoContext = dynamic_cast<brls::PsvVideoContext *>(brls::Application::getPlatform()->getVideoContext());
    NVGXMwindow *gxm = videoContext->getWindow();
    NVGcontext *vg = brls::Application::getNVGContext();
    mpv_gxm_init_params gxm_params = {
        .context = gxm->context,
        .shader_patcher = gxm->shader_patcher,
        .buffer_index = 0,
        .msaa = SCE_GXM_MULTISAMPLE_4X,
    };
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_GXM)},
        {MPV_RENDER_PARAM_GXM_INIT_PARAMS, &gxm_params},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };

    if (!mpv_fbo.render_target) {
        int texture_width = DISPLAY_WIDTH;
        int texture_height = DISPLAY_HEIGHT;
        int texture_stride = ALIGN(texture_width, 8);
        nvg_image = nvgCreateImageRGBA(vg, texture_width, texture_height, 0, nullptr);
        NVGXMtexture *texture = nvgxmImageHandle(vg, nvg_image);

        NVGXMframebufferInitOptions framebufferOpts = {
            .display_buffer_count = 1,  // Must be 1 for custom FBOs
            .scenesPerFrame = 1,
            .render_target = texture,
            .color_format = SCE_GXM_COLOR_FORMAT_U8U8U8U8_ABGR,
            .color_surface_type = SCE_GXM_COLOR_SURFACE_LINEAR,
            .display_width = texture_width,
            .display_height = texture_height,
            .display_stride = texture_stride,
        };
        NVGXMframebuffer *fbo = gxmCreateFramebuffer(&framebufferOpts);
        mpv_fbo.render_target = fbo->gxm_render_target;
        mpv_fbo.color_surface = &fbo->gxm_color_surfaces[0].surface;
        mpv_fbo.depth_stencil_surface = &fbo->gxm_depth_stencil_surface;
        mpv_fbo.w = texture_width;
        mpv_fbo.h = texture_height;
    }
#else
    mpv_opengl_init_params gl_init_params{get_proc_address, nullptr};
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl_init_params},
#if defined(GLFW_EXPOSE_NATIVE_X11)
        {MPV_RENDER_PARAM_X11_DISPLAY, glfwGetX11Display()},
#endif
#if defined(GLFW_EXPOSE_NATIVE_WAYLAND)
        {MPV_RENDER_PARAM_WL_DISPLAY, glfwGetWaylandDisplay()},
#endif
#if MPV_CLIENT_API_VERSION >= MPV_MAKE_VERSION(2, 7)
        {MPV_RENDER_PARAM_RENDERER, const_cast<char *>(renderer)},
#endif
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
#endif

#ifndef ANDROID
    if (mpv_render_context_create(&mpv_context, mpv, params) < 0) {
        mpv_terminate_destroy(mpv);
        brls::fatal("failed to initialize mpv context");
    }
#endif
#ifdef BOREALIS_USE_D3D11
    misc::initCrashDump();
#endif
    brls::Logger::info("version: {} ffmpeg {}", getString("mpv-version"), getString("ffmpeg-version"));

    this->command("set", "audio-client-name", AppVersion::getPackageName().c_str());
    // set event callback
    mpv_set_wakeup_callback(mpv, on_wakeup, this);
#ifndef ANDROID
    // set render callback
    mpv_render_context_set_update_callback(mpv_context, on_update, this);
#endif

    focusSubscription = brls::Application::getWindowFocusChangedEvent()->subscribe([this](bool focus) {
        static bool playing = false;
        if (!focus) {
            // application is sleep, save the current state
            playing = !isPaused();
            command("set", "pause", "yes");
        } else if (playing) {  // application is on top
            command("set", "pause", "no");
        }
#if defined(ANDROID)
        this->enableVO(focus);
#endif
    });

    sizeSubscription = brls::Application::getWindowSizeChangedEvent()->subscribe([this]() {
        // Docking/undocking the Switch swaps the framebuffer between 1280x720
        // and 1920x1080 while the borealis layout stays in 1280x720 points, so
        // the rect guard in draw() never fires; refresh mpv_fbo.w/h (pixels)
        // from the new Application::windowWidth/Height here.
        setFrameSize(this->rect);
    });

#if defined(BOREALIS_USE_OPENGL) && !defined(MPV_SW_RENDER)
    this->initializeVideo();
#endif
}

void MPVCore::initializeVideo() {
#if defined(BOREALIS_USE_OPENGL) && !defined(MPV_SW_RENDER)
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &default_framebuffer);
#if defined(MPV_USE_FB)
    if (this->media_texture != 0) return;

    int texW = std::max(1, (int)brls::Application::windowWidth);
    int texH = std::max(1, (int)brls::Application::windowHeight);

    glGenTextures(1, &this->media_texture);
    glBindTexture(GL_TEXTURE_2D, this->media_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texW, texH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenFramebuffers(1, &this->media_framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, this->media_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, this->media_texture, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        brls::Logger::error("MPVCore: glCheckFramebufferStatus failed");
    }

    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, default_framebuffer);
    this->mpv_fbo.fbo = (int)this->media_framebuffer;
    this->mpv_fbo.w = texW;
    this->mpv_fbo.h = texH;

    GLuint vertexShader = createShader(GL_VERTEX_SHADER, vertexShaderSource);
    GLuint fragmentShader = createShader(GL_FRAGMENT_SHADER, fragmentShaderSource);
    GLuint shaderProgram = linkProgram(vertexShader, fragmentShader);
    if (vertexShader) glDeleteShader(vertexShader);
    if (fragmentShader) glDeleteShader(fragmentShader);
    this->shader.prog = shaderProgram;

    unsigned int indices[] = {0, 1, 3, 1, 2, 3};
    glGenBuffers(1, &this->shader.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, this->shader.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    glGenBuffers(1, &this->shader.ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, this->shader.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

#ifdef MPV_USE_VAO
    glGenVertexArrays(1, &this->shader.vao);
    glBindVertexArray(this->shader.vao);
    glBindBuffer(GL_ARRAY_BUFFER, this->shader.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, this->shader.ebo);

    GLint aPos = glGetAttribLocation(shaderProgram, "aPos");
    glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void *)nullptr);
    glEnableVertexAttribArray(aPos);

    GLint aTexCoord = glGetAttribLocation(shaderProgram, "aTexCoord");
    glVertexAttribPointer(aTexCoord, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void *)(3 * sizeof(float)));
    glEnableVertexAttribArray(aTexCoord);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
#endif
    brls::Logger::info("MPVCore: initialized offscreen FBO ({}x{})", texW, texH);
#else
    glBindFramebuffer(GL_FRAMEBUFFER, default_framebuffer);
    mpv_fbo.fbo = default_framebuffer;
#endif
#endif
}

void MPVCore::uninitializeVideo() {
#if defined(MPV_USE_FB)
    if (media_framebuffer != 0) glDeleteFramebuffers(1, &media_framebuffer);
    if (media_texture != 0) glDeleteTextures(1, &media_texture);
    if (shader.vbo != 0) glDeleteBuffers(1, &shader.vbo);
    if (shader.ebo != 0) glDeleteBuffers(1, &shader.ebo);
    if (shader.prog != 0) glDeleteProgram(shader.prog);
#ifdef MPV_USE_VAO
    if (shader.vao != 0) glDeleteVertexArrays(1, &shader.vao);
    shader.vao = 0;
#endif
    media_framebuffer = 0;
    media_texture = 0;
    shader.vbo = 0;
    shader.ebo = 0;
    shader.prog = 0;
#endif
}

void MPVCore::clean() {
    if (this->mpv) check_error(mpv_command_string(this->mpv, "quit"));
    brls::Application::getWindowFocusChangedEvent()->unsubscribe(focusSubscription);
    brls::Application::getWindowSizeChangedEvent()->unsubscribe(sizeSubscription);

    this->uninitializeVideo();

    brls::Logger::info("trying free mpv context");
    if (this->mpv_context) {
        mpv_render_context_free(this->mpv_context);
        this->mpv_context = nullptr;
    }

    brls::Logger::info("trying terminate mpv");
    if (this->mpv) {
        mpv_terminate_destroy(this->mpv);
        // mpv_destroy(this->mpv);
        this->mpv = nullptr;
    }
#ifdef BOREALIS_USE_D3D11
    // mpv 销毁时会对共享的 device context 调用 ClearState()，清空 render target 与 viewport。
    // 重新绑定 render target，并恢复 viewport（否则要等窗口 resize 才恢复）。
    D3D11_CONTEXT->beginFrame();
    ID3D11DeviceContext *ctx = nullptr;
    D3D11_CONTEXT->getDevice()->GetImmediateContext(&ctx);
    if (ctx) {
        D3D11_VIEWPORT vp = {0, 0, (float)brls::Application::windowWidth,
            (float)brls::Application::windowHeight, 0, 1};
        ctx->RSSetViewports(1, &vp);
        ctx->Release();
    }
#endif
#ifdef ANDROID
    deleteSurfaceObj();
#endif
}

void MPVCore::restart() {
    this->clean();
    this->init();

    setFrameSize(rect);
}

MPVMap MPVCore::supportCodecs() {
    MPVMap codecs;
    mpv_node node;
    mpv_get_property(mpv, "decoder-list", MPV_FORMAT_NODE, &node);
    if (node.format == MPV_FORMAT_NODE_ARRAY) {
        mpv_node_list *codec_list = node.u.list;
        for (int i = 0; i < codec_list->num; i++) {
            if (codec_list->values[i].format == MPV_FORMAT_NODE_MAP) {
                mpv_node_list *codec_map = codec_list->values[i].u.list;
                std::string name, desc;
                for (int n = 0; n < codec_map->num; n++) {
                    char *key = codec_map->keys[n];
                    if (strcmp(key, "codec") == 0) {
                        name = codec_map->values[n].u.string;
                    } else if (strcmp(key, "description") == 0) {
                        desc = codec_map->values[n].u.string;
                    }
                }
                codecs.insert(std::make_pair(name, desc));
            }
        }
    }
    mpv_free_node_contents(&node);
    return codecs;
}

void MPVCore::setFrameSize(brls::Rect area) {
    rect = area;
    if (std::isnan(rect.getWidth()) || std::isnan(rect.getHeight())) return;

#ifdef MPV_SW_RENDER
#ifdef BOREALIS_USE_D3D11
    // 使用 dx11 的拷贝交换，否则视频渲染异常
    const static int mpvImageFlags = NVG_IMAGE_STREAMING | NVG_IMAGE_COPY_SWAP;
#else
    const static int mpvImageFlags = 0;
#endif
    int drawWidth = rect.getWidth() * brls::Application::windowScale;
    int drawHeight = rect.getHeight() * brls::Application::windowScale;
    if (drawWidth == 0 || drawHeight == 0) return;
    int frameSize = drawWidth * drawHeight;

    if (pixels != nullptr && frameSize > sw_size[0] * sw_size[1]) {
        brls::Logger::debug("Enlarge video surface buffer");
        free(pixels);
        pixels = nullptr;
    }

    if (pixels == nullptr) {
        pixels = malloc(frameSize * PIXCEL_SIZE);
        mpv_params[3].data = pixels;
    }

    auto vg = brls::Application::getNVGContext();
    if (nvg_image) nvgDeleteImage(vg, nvg_image);
    nvg_image = nvgCreateImageRGBA(vg, drawWidth, drawHeight, mpvImageFlags, (const unsigned char *)pixels);

    sw_size[0] = drawWidth;
    sw_size[1] = drawHeight;
    pitch = PIXCEL_SIZE * drawWidth;
#elif defined(BOREALIS_USE_GXM)
    // This line will be called between beginFrame() and endFrame() in Application::frame(),
    // but mpvRenderContextRender(...) will call functions similar to beginFrame() and endFrame() to draw content to FBO,
    // and that will cause error in GXM, so call in brls::sync to make the mpv drawing calls outside the brls::Application::frame().
    brls::sync([this]() {
        if (!this->mpv_context) return;
        mpv_render_context_render(this->mpv_context, mpv_params);
        mpv_render_context_report_swap(this->mpv_context);
    });
#elif defined(MPV_USE_FB)
    if (this->media_texture == 0 || !this->mpv_context) return;
    int drawWidth = (int)(rect.getWidth() * brls::Application::windowScale);
    int drawHeight = (int)(rect.getHeight() * brls::Application::windowScale);
    if (drawWidth <= 0 || drawHeight <= 0) return;

    glBindTexture(GL_TEXTURE_2D, this->media_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, drawWidth, drawHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindTexture(GL_TEXTURE_2D, 0);
    this->mpv_fbo.w = drawWidth;
    this->mpv_fbo.h = drawHeight;

    float new_min_x = rect.getMinX() / brls::Application::contentWidth * 2.0f - 1.0f;
    float new_min_y = 1.0f - rect.getMinY() / brls::Application::contentHeight * 2.0f;
    float new_max_x = rect.getMaxX() / brls::Application::contentWidth * 2.0f - 1.0f;
    float new_max_y = 1.0f - rect.getMaxY() / brls::Application::contentHeight * 2.0f;

    vertices[0] = new_max_x;
    vertices[1] = new_min_y;
    vertices[5] = new_max_x;
    vertices[6] = new_max_y;
    vertices[10] = new_min_x;
    vertices[11] = new_max_y;
    vertices[15] = new_min_x;
    vertices[16] = new_min_y;

    glBindBuffer(GL_ARRAY_BUFFER, this->shader.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    if (!this->video_stopped) {
        mpv_render_context_render(this->mpv_context, this->mpv_params);
        glBindFramebuffer(GL_FRAMEBUFFER, this->default_framebuffer);
        glViewport(0, 0, (GLsizei)brls::Application::windowWidth, (GLsizei)brls::Application::windowHeight);
        mpv_render_context_report_swap(this->mpv_context);
    }
#elif !defined(BOREALIS_USE_D3D11)
    // Using default framebuffer
    this->mpv_fbo.w = brls::Application::windowWidth;
    this->mpv_fbo.h = brls::Application::windowHeight;
#endif
}

bool MPVCore::isValid() {
#ifdef ANDROID
    return true;
#else
    return mpv_context != nullptr;
#endif
}

void MPVCore::draw(brls::Rect area, float alpha) {
    if (mpv_context == nullptr) return;
    if (!(this->rect == area)) this->setFrameSize(area);

#ifdef MPV_SW_RENDER
    if (!pixels) return;

    auto *vg = brls::Application::getNVGContext();
    nvgUpdateImage(vg, nvg_image, (const unsigned char *)pixels);

    // draw black background
    nvgBeginPath(vg);
    nvgFillColor(vg, NVGcolor{0, 0, 0, alpha});
    nvgRect(vg, rect.getMinX(), rect.getMinY(), rect.getWidth(), rect.getHeight());
    nvgFill(vg);

    // draw video
    nvgBeginPath(vg);
    nvgRect(vg, rect.getMinX(), rect.getMinY(), rect.getWidth(), rect.getHeight());
    nvgFillPaint(vg, nvgImagePattern(vg, 0, 0, rect.getWidth(), rect.getHeight(), 0, nvg_image, alpha));
    nvgFill(vg);
#elif defined(BOREALIS_USE_GXM)
    NVGcontext *vg = brls::Application::getNVGContext();
    NVGpaint img =
        nvgImagePattern(vg, area.getMinX(), area.getMinY(), area.getWidth(), area.getHeight(), 0, nvg_image, alpha);
    nvgBeginPath(vg);
    nvgRect(vg, area.getMinX(), area.getMinY(), area.getWidth(), area.getHeight());
    nvgFillPaint(vg, img);
    nvgFill(vg);
#elif defined(ANDROID)
#elif defined(MPV_USE_FB)
    if (alpha >= 1 && !this->video_stopped && this->media_texture != 0 && this->shader.prog != 0) {
        glUseProgram(shader.prog);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, this->media_texture);
#ifdef MPV_USE_VAO
        glBindVertexArray(shader.vao);
#else
        glBindBuffer(GL_ARRAY_BUFFER, shader.vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, shader.ebo);
        GLint aPos = glGetAttribLocation(shader.prog, "aPos");
        glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void *)nullptr);
        glEnableVertexAttribArray(aPos);
        GLint aTexCoord = glGetAttribLocation(shader.prog, "aTexCoord");
        glVertexAttribPointer(aTexCoord, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void *)(3 * sizeof(float)));
        glEnableVertexAttribArray(aTexCoord);
#endif
        if (alpha < 1) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        } else {
            glDisable(GL_BLEND);
        }
        GLint alphaID = glGetUniformLocation(shader.prog, "Alpha");
        glUniform1f(alphaID, alpha);

        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
#ifdef MPV_USE_VAO
        glBindVertexArray(0);
#endif
        glBindTexture(GL_TEXTURE_2D, 0);
        glUseProgram(0);
    }
#else
    // 只在非透明时绘制视频，可以避免退出页面时视频画面残留
    if (alpha >= 1 && !this->video_stopped) {
#ifdef BOREALIS_USE_D3D11
        ID3D11Texture2D *tex = nullptr;
        auto swapChain = D3D11_CONTEXT->getSwapChain();
        swapChain->GetBuffer(0, IID_PPV_ARGS(&tex));
        mpv_fbo.tex = tex;
#elif defined(BOREALIS_USE_DEKO3D)
        static auto videoContext =
            dynamic_cast<brls::SwitchVideoContext *>(brls::Application::getPlatform()->getVideoContext());
        this->mpv_fbo.tex = videoContext->getFramebuffer();
        videoContext->queueSignalFence(&readyFence);
        videoContext->queueFlush();
#endif
        // 绘制视频
        uint64_t render_flags = mpv_render_context_update(this->mpv_context);
        mpv_render_context_render(this->mpv_context, mpv_params);
#ifdef BOREALIS_USE_D3D11
        tex->Release();
        D3D11_CONTEXT->beginFrame();
#elif defined(BOREALIS_USE_DEKO3D)
        videoContext->queueWaitFence(&doneFence);
#elif defined(BOREALIS_USE_OPENGL)
        glBindFramebuffer(GL_FRAMEBUFFER, default_framebuffer);
        glViewport(0, 0, brls::Application::windowWidth, brls::Application::windowHeight);
#endif
        if (render_flags & MPV_RENDER_UPDATE_FRAME) {
            mpv_render_context_report_swap(this->mpv_context);
        }
    }
#endif
}

std::string MPVCore::getCacheSpeed() const {
    if ((cache_speed >> 20) > 0) {
        return fmt::format("{:.2f} MB/s", (cache_speed >> 10) / 1024.0f);
    } else if ((cache_speed >> 10) > 0) {
        return fmt::format("{:.2f} KB/s", cache_speed / 1024.0f);
    } else {
        return fmt::format("{} B/s", cache_speed);
    }
}

void MPVCore::eventMainLoop() {
    while (true) {
        mpv_event *event = mpv_wait_event(this->mpv, 0);
        switch (event->event_id) {
        case MPV_EVENT_NONE:
            return;
        case MPV_EVENT_LOG_MESSAGE: {
            auto log = reinterpret_cast<mpv_event_log_message *>(event->data);
            std::string text = log->text;
            while (!text.empty() && text.back() == '\n') text.pop_back();
            if (log->log_level <= MPV_LOG_LEVEL_ERROR) {
                brls::Logger::error("{}: {}", log->prefix, text);
                this->lastLogError = fmt::format("{}: {}", log->prefix, text);
            } else if (log->log_level <= MPV_LOG_LEVEL_WARN) {
                brls::Logger::warning("{}: {}", log->prefix, text);
            } else if (log->log_level <= MPV_LOG_LEVEL_INFO) {
                brls::Logger::info("{}: {}", log->prefix, text);
            } else if (log->log_level <= MPV_LOG_LEVEL_V) {
                brls::Logger::debug("{}: {}", log->prefix, text);
            } else {
                brls::Logger::verbose("{}: {}", log->prefix, text);
            }
            break;
        }
        case MPV_EVENT_SHUTDOWN:
            brls::Logger::debug("MPVCore => EVENT_SHUTDOWN");
            return;
        case MPV_EVENT_FILE_LOADED:
            brls::Logger::info("MPVCore => EVENT_FILE_LOADED");
            // event 8: 文件预加载结束，准备解码
            mpvCoreEvent.fire(MpvEventEnum::MPV_LOADED);
            break;
        case MPV_EVENT_START_FILE:
            // event 6: 开始加载文件
            brls::Logger::info("MPVCore => EVENT_START_FILE");
            SubtitleRenderer::instance().clearMpvSubText();
            mpvCoreEvent.fire(MpvEventEnum::START_FILE);
            mpvCoreEvent.fire(MpvEventEnum::LOADING_START);
            break;
        case MPV_EVENT_PLAYBACK_RESTART:
            // event 21: 开始播放文件（一般是播放或调整进度结束之后触发）
            brls::Logger::info("MPVCore => EVENT_PLAYBACK_RESTART");
            this->video_stopped = false;
            if (this->isPaused())
                mpvCoreEvent.fire(MpvEventEnum::MPV_PAUSE);
            else
                mpvCoreEvent.fire(MpvEventEnum::MPV_RESUME);
            break;
        case MPV_EVENT_END_FILE: {
            // event 7: 文件播放结束
            this->video_stopped = true;
            auto node = (mpv_event_end_file *)event->data;
            if (node->reason == MPV_END_FILE_REASON_ERROR) {
                this->lastFileError = mpv_error_string(node->error);
                brls::Logger::error("MPVCore => FILE ERROR: {} ({})", this->lastFileError, this->lastLogError);
                this->stop();
                mpvCoreEvent.fire(MpvEventEnum::MPV_FILE_ERROR);
            } else if (node->reason == MPV_END_FILE_REASON_EOF) {
                brls::Logger::info("MPVCore => END_OF_FILE");
                mpvCoreEvent.fire(MpvEventEnum::END_OF_FILE);
            } else {
                brls::Logger::info("MPVCore => STOP");
                mpvCoreEvent.fire(MpvEventEnum::MPV_STOP);
            }
            break;
        }
        case MPV_EVENT_COMMAND_REPLY: {
            mpv_event_command *cmd = (mpv_event_command *)event->data;
            if (event->error) {
                brls::Logger::error("MPVCore => COMMAND ERROR: {}", mpv_error_string(event->error));
                break;
            }
            if (event->reply_userdata > 0 && cmd->result.format == MPV_FORMAT_NODE_MAP) {
                mpv_node_list *node_list = cmd->result.u.list;
                for (int i = 0; i < node_list->num; i++) {
                    std::string key = node_list->keys[i];
                    auto &value = node_list->values[i];
                    if (key == "playlist_entry_id" && value.format == MPV_FORMAT_INT64) {
                        this->mpvCommandReply.fire(event->reply_userdata, value.u.int64);
                    }
                }
            }
            break;
        }
        case MPV_EVENT_PROPERTY_CHANGE: {
            /// https://mpv.io/manual/stable/#property-list
            mpv_event_property *prop = (mpv_event_property *)event->data;
            if (prop->format == MPV_FORMAT_NONE) {
                if (event->reply_userdata == 11) {
                    SubtitleRenderer::instance().clearMpvSubText();
                } else if (event->reply_userdata == 12) {
                    SubtitleRenderer::instance().clearMpvSubText();
                    command("set", "sub-visibility", "no");
                }
                break;
            }

            switch (event->reply_userdata) {
            case 1:  // core-idle
                if (!*(int *)prop->data) {
                    mpvCoreEvent.fire(MpvEventEnum::LOADING_END);
                } else if (!this->video_stopped) {
                    brls::Logger::debug("MPVCore => IDLE");
                    mpvCoreEvent.fire(MpvEventEnum::LOADING_START);
                }
                break;
            case 2:  // pause
                this->video_paused = *(int *)prop->data;
                if (this->video_paused) {
                    brls::Logger::info("MPVCore => PAUSE");
                    mpvCoreEvent.fire(MpvEventEnum::MPV_PAUSE);
                } else if (!this->video_stopped) {
                    brls::Logger::info("MPVCore => RESUME");
                    mpvCoreEvent.fire(MpvEventEnum::MPV_RESUME);
                }
                break;
            case 3:  // duration
                duration = *(int64_t *)prop->data;
                if (duration >= 0) {
                    brls::Logger::debug("MPVCore => DURATION: {}", duration);
                    mpvCoreEvent.fire(MpvEventEnum::UPDATE_DURATION);
                }
                break;
            case 4:  // playback-time
                this->playback_time = *(double *)prop->data;
                if (video_progress != (int64_t)playback_time) {
                    video_progress = (int64_t)playback_time;
                    mpvCoreEvent.fire(MpvEventEnum::UPDATE_PROGRESS);
                }
                break;
            case 5:  // cache-speed
                this->cache_speed = *(int64_t *)prop->data;
                mpvCoreEvent.fire(MpvEventEnum::CACHE_SPEED_CHANGE);
                break;
            case 9:  // speed
                this->video_speed = *(double *)prop->data;
                mpvCoreEvent.fire(VIDEO_SPEED_CHANGE);
                break;
            case 10:  // volume
                if (*(int64_t *)prop->data > 0 && this->volume == 0) {
                    mpvCoreEvent.fire(VIDEO_UNMUTE);
                } else if (*(int64_t *)prop->data == 0 && this->volume > 0) {
                    mpvCoreEvent.fire(VIDEO_MUTE);
                }
                this->volume = *(int64_t *)prop->data;
                break;
            case 11: {  // sub-text
                if (prop->format == MPV_FORMAT_STRING && prop->data) {
                    const char *txt = *(const char **)prop->data;
                    SubtitleRenderer::instance().setMpvSubText(txt ? txt : "");
                } else {
                    SubtitleRenderer::instance().clearMpvSubText();
                }
                break;
            }
            case 12: {  // sid
                int64_t sid = *(int64_t *)prop->data;
                if (sid <= 0) {
                    SubtitleRenderer::instance().clearMpvSubText();
                    command("set", "sub-visibility", "no");
                } else {
                    std::string codec = getString("current-tracks/sub/codec");
                    bool isBitmap = (codec == "hdmv_pgs_subtitle" || codec == "dvd_subtitle" ||
                                     codec == "dvb_subtitle" || codec == "xsub");
                    command("set", "sub-visibility", isBitmap ? "yes" : "no");
                    if (isBitmap) {
                        SubtitleRenderer::instance().clearMpvSubText();
                    }
                }
                break;
            }
            default:
                brls::Logger::debug("MPVCore => PROPERTY_CHANGE `{}` type {}", prop->name, int(prop->format));
            }
            break;
        }
        default:;
        }
    }
}

void MPVCore::reset() {
    brls::Logger::debug("MPVCore::reset");
    mpvCoreEvent.fire(MpvEventEnum::RESET);
    this->stop();
    this->video_stopped = true;
    this->video_paused = false;
    this->duration = 0;     // second
    this->cache_speed = 0;  // Bps
    this->playback_time = 0;
    this->video_progress = 0;

    setFrameSize(rect);
}

static void setDemuxerLavfOptions(mpv_handle *mpv, const std::vector<std::pair<const char *, const char *>> &opts) {
    if (!mpv) return;
    std::vector<char *> keys;
    std::vector<mpv_node> values;
    keys.reserve(opts.size());
    values.reserve(opts.size());
    for (const auto &kv : opts) {
        keys.push_back(const_cast<char *>(kv.first));
        mpv_node node{};
        node.format = MPV_FORMAT_STRING;
        node.u.string = const_cast<char *>(kv.second);
        values.push_back(node);
    }
    mpv_node_list list{};
    list.num = static_cast<int>(opts.size());
    list.keys = opts.empty() ? nullptr : keys.data();
    list.values = opts.empty() ? nullptr : values.data();
    mpv_node mapNode{};
    mapNode.format = MPV_FORMAT_NODE_MAP;
    mapNode.u.list = &list;
    check_error(mpv_set_property(mpv, "demuxer-lavf-o", MPV_FORMAT_NODE, &mapNode));
}

void MPVCore::setUrl(const std::string &url, const std::string &extra, const std::string &method, uint64_t userdata) {
    brls::Logger::debug("MPVCore {} ({}) extra: ({})", method, url, extra);
    this->lastUrl = url;
    this->lastLogError.clear();
    this->lastFileError.clear();
    std::string lowerUrl = url;
    for (char &c : lowerUrl) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (lowerUrl.find(".m3u8") != std::string::npos || lowerUrl.find(".m3u") != std::string::npos) {
        // HLS/m3u8 分片由 FFmpeg hls demuxer 内部发起 HTTP 请求：
        // - http_persistent=0 / http_multiple=0: 关闭长连接复用与并发双连接，避免空闲断开导致停缓冲或争抢 NAS 转码进程
        // - reconnect_streamed=1 / rw_timeout=30000000: 无 Content-Length 的实时转码分片也能断线重连并在 30s 内超时恢复
        // - seg_format_options=correct_ts_overflow=0: 下发到每个 .ts 子 demuxer，防止 PTS 跳变触发伪溢出误判从而提前停止预读
        setDemuxerLavfOptions(this->mpv, {
            {"http_persistent", "0"},
            {"http_multiple", "0"},
            {"http_seekable", "0"},
            {"reconnect", "1"},
            {"reconnect_streamed", "1"},
            {"reconnect_delay_max", "5"},
            {"reconnect_on_network_error", "1"},
            {"reconnect_on_http_error", "5xx"},
            {"seg_max_retry", "3"},
            {"rw_timeout", "30000000"},
            {"correct_ts_overflow", "0"},
            {"seg_format_options", "correct_ts_overflow=0"},
        });
    } else {
        setDemuxerLavfOptions(this->mpv, {});
    }
    if (mpv_client_api_version() >= MPV_MAKE_VERSION(2, 3)) {
        const char *cmd[] = {"loadfile", url.c_str(), method.c_str(), "0", extra.c_str(), nullptr};
        mpv_command_async(this->mpv, userdata, cmd);
    } else {
        const char *cmd[] = {"loadfile", url.c_str(), method.c_str(), extra.c_str(), nullptr};
        mpv_command_async(this->mpv, userdata, cmd);
    }
}

std::string MPVCore::getLastError() const {
    std::string msg = this->lastFileError;
    if (!this->lastLogError.empty()) {
        if (!msg.empty()) msg += "\n";
        msg += this->lastLogError;
    }
    if (!this->lastUrl.empty()) {
        if (!msg.empty()) msg += "\n";
        msg += "URL: " + this->lastUrl;
    }
    return msg;
}

void MPVCore::setHttpHeaders(const std::vector<std::string> &headers) {
    if (!this->mpv) return;
    if (headers.empty()) {
        mpv_node_list empty_list{};
        mpv_node empty_node{};
        empty_node.format = MPV_FORMAT_NODE_ARRAY;
        empty_node.u.list = &empty_list;
        check_error(mpv_set_property(this->mpv, "http-header-fields", MPV_FORMAT_NODE, &empty_node));
        return;
    }
    std::vector<std::string> filteredHeaders;
    filteredHeaders.reserve(headers.size());
    for (const auto &h : headers) {
        if (h.rfind("User-Agent:", 0) == 0 || h.rfind("user-agent:", 0) == 0) {
            std::string ua = h.substr(11);
            while (!ua.empty() && ua.front() == ' ') ua.erase(ua.begin());
            if (!ua.empty()) {
                mpv_set_property_string(this->mpv, "user-agent", ua.c_str());
            }
        } else {
            filteredHeaders.push_back(h);
        }
    }
    if (filteredHeaders.empty()) return;
    std::vector<mpv_node> items(filteredHeaders.size());
    for (size_t i = 0; i < filteredHeaders.size(); ++i) {
        items[i].format = MPV_FORMAT_STRING;
        items[i].u.string = const_cast<char *>(filteredHeaders[i].c_str());
    }
    mpv_node_list list{};
    list.num = static_cast<int>(items.size());
    list.values = items.data();
    mpv_node array_node{};
    array_node.format = MPV_FORMAT_NODE_ARRAY;
    array_node.u.list = &list;
    check_error(mpv_set_property(this->mpv, "http-header-fields", MPV_FORMAT_NODE, &array_node));
}

void MPVCore::togglePlay() { this->command("cycle", "pause"); }

void MPVCore::stop() { this->command("stop"); }

void MPVCore::seek(double value, const std::string &flags) {
    std::string pos = std::to_string(value);
    this->command("seek", pos.c_str(), flags.c_str());
}

bool MPVCore::isStopped() const { return video_stopped; }

bool MPVCore::isPaused() { return video_paused; }

double MPVCore::getSpeed() const { return video_speed; }

void MPVCore::setSpeed(double value) {
    std::string speed = std::to_string(value);
    this->command("set", "speed", speed.c_str());
}

void MPVCore::enableVO(bool value) { mpv_set_option_string(mpv, "vo", value ? MPVCore::VO.c_str() : "null"); }

void MPVCore::setAspect(const std::string &value) {
    if (value == "auto") {
        this->command("set", "keepaspect", "yes");
        this->command("set", "video-aspect-override", "no");
        this->command("set", "panscan", "0.0");
    } else if (value == "stretch") {  // 拉伸全屏
        this->command("set", "keepaspect", "no");
        this->command("set", "video-aspect-override", "-1");
        this->command("set", "panscan", "0.0");
    } else if (value == "crop") {  // 裁剪填充
        this->command("set", "keepaspect", "yes");
        this->command("set", "video-aspect-override", "-1");
        this->command("set", "panscan", "1.0");
    } else if (!value.empty()) {
        this->command("set", "keepaspect", "yes");
        this->command("set", "video-aspect-override", value.c_str());
        this->command("set", "panscan", "0.0");
    }
}

std::string MPVCore::getString(const std::string &key) {
    char *value = nullptr;
    mpv_get_property(mpv, key.c_str(), MPV_FORMAT_STRING, &value);
    if (!value) return "";
    std::string result = std::string{value};
    mpv_free(value);
    return result;
}

double MPVCore::getDouble(const std::string &key) {
    double value = 0;
    mpv_get_property(mpv, key.c_str(), MPV_FORMAT_DOUBLE, &value);
    return value;
}

void MPVCore::setDouble(const std::string &key, double value) {
    mpv_set_property_async(mpv, 0, key.c_str(), MPV_FORMAT_DOUBLE, &value);
}

int64_t MPVCore::getInt(const std::string &key, int64_t default_value) {
    int64_t value = default_value;
    mpv_get_property(mpv, key.c_str(), MPV_FORMAT_INT64, &value);
    return value;
}

void MPVCore::setInt(const std::string &key, int64_t value) {
    mpv_set_property_async(mpv, 0, key.c_str(), MPV_FORMAT_INT64, &value);
}

std::unordered_map<std::string, mpv_node> MPVCore::getNodeMap(const std::string &key) {
    mpv_node node;
    std::unordered_map<std::string, mpv_node> nodeMap;
    if (mpv_get_property(mpv, key.c_str(), MPV_FORMAT_NODE, &node) >= 0) {
        if (node.format == MPV_FORMAT_NODE_MAP) {
            mpv_node_list *node_list = node.u.list;
            for (int i = 0; i < node_list->num; i++) {
                std::string key = node_list->keys[i];
                mpv_node &value = node_list->values[i];
                nodeMap.insert(std::make_pair(key, value));
            }
        }
        mpv_free_node_contents(&node);
    }
    return nodeMap;
}