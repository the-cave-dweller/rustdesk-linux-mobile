#include "DroidVideo.h"
#include <epoxy/egl.h>
#include <epoxy/gl.h>
#include <dlfcn.h>
#include <memory>

namespace {
// All GL work belongs to a separate, shared GDK context on GTK's thread.
struct Current {
  GdkGLContext *previous = gdk_gl_context_get_current();
  explicit Current(GdkGLContext *ctx) {
    if (previous) g_object_ref(previous);
    gdk_gl_context_make_current(ctx);
  }
  ~Current() {
    if (previous) {
      gdk_gl_context_make_current(previous);
      g_object_unref(previous);
    } else {
      gdk_gl_context_clear_current();
    }
  }
};

// The output texture may outlive the page or be dropped by a render thread.
struct Output {
  GdkGLContext *context;
  GLuint id;
  static void release(gpointer data) {
    g_idle_add_full(G_PRIORITY_HIGH_IDLE, +[](gpointer p) -> gboolean {
      std::unique_ptr<Output> out(static_cast<Output *>(p));
      {
        Current bind(out->context);
        if (gdk_gl_context_get_current() == out->context) glDeleteTextures(1, &out->id);
      }
      g_object_unref(out->context);
      return G_SOURCE_REMOVE;
    }, data, nullptr);
  }
};

GLuint shader(GLenum kind, const char *code) {
  GLuint id = glCreateShader(kind);
  glShaderSource(id, 1, &code, nullptr);
  glCompileShader(id);
  GLint ok = GL_FALSE;
  glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
  if (ok) return id;
  glDeleteShader(id);
  return 0;
}

constexpr const char *vertex = R"(#version 300 es
out vec2 uv;
void main() {
  uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
  gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
})";
constexpr const char *fragment = R"(#version 300 es
#extension GL_OES_EGL_image_external_essl3 : require
precision highp float;
uniform samplerExternalOES video;
in vec2 uv;
out vec4 color;
void main() { color = vec4(texture(video, uv).rgb, 1.0); })";
}  // namespace

DroidVideo *DroidVideo::create(GtkWidget *widget) {
  if (!droidVideoEnabled()) return nullptr;
  auto *native = gtk_widget_get_native(widget);
  auto *renderer = native ? gtk_native_get_renderer(native) : nullptr;
  if (!renderer || !GSK_IS_GL_RENDERER(renderer)) return nullptr;
  std::unique_ptr<DroidVideo> video(new DroidVideo);
  if (!video->init(gtk_widget_get_display(widget))) return nullptr;
  return video.release();
}

bool DroidVideo::init(GdkDisplay *display) {
  library_ = dlopen("libgstdroid-1.0.so.0", RTLD_NOW | RTLD_LOCAL);
  if (!library_) return false;
  native_ = reinterpret_cast<decltype(native_)>(dlsym(library_,
      "gst_droid_media_buffer_memory_get_buffer_from_gst_buffer"));
  if (!native_) return false;
  context_ = gdk_display_create_gl_context(display, nullptr);
  if (!context_) return false;
  gdk_gl_context_set_allowed_apis(context_, GDK_GL_API_GLES);
  gdk_gl_context_set_required_version(context_, 3, 0);
  if (!gdk_gl_context_realize(context_, nullptr)) return false;
  Current bind(context_);
  if (gdk_gl_context_get_current() != context_ || gdk_gl_context_get_api(context_) != GDK_GL_API_GLES)
    return false;
  EGLDisplay dpy = eglGetCurrentDisplay();
  if (!dpy || !epoxy_has_egl_extension(dpy, "EGL_ANDROID_image_native_buffer") ||
      !epoxy_has_egl_extension(dpy, "EGL_KHR_image_base") ||
      !epoxy_has_gl_extension("GL_OES_EGL_image_external_essl3")) return false;

  GLuint vs = shader(GL_VERTEX_SHADER, vertex), fs = shader(GL_FRAGMENT_SHADER, fragment);
  if (vs && fs) {
    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
  }
  glDeleteShader(vs);
  glDeleteShader(fs);
  GLint ok = GL_FALSE;
  if (program_) glGetProgramiv(program_, GL_LINK_STATUS, &ok);
  if (!ok) return false;

  glGenFramebuffers(1, &framebuffer_);
  glGenTextures(1, &external_);
  glBindTexture(GL_TEXTURE_EXTERNAL_OES, external_);
  glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  if (glGetError() != GL_NO_ERROR) return false;
  display_ = reinterpret_cast<uintptr_t>(dpy);
  return true;
}

DroidVideo::~DroidVideo() {
  if (program_ || framebuffer_ || external_) {
    Current bind(context_);
    if (gdk_gl_context_get_current() == context_) {
      glDeleteTextures(1, &external_);
      glDeleteFramebuffers(1, &framebuffer_);
      glDeleteProgram(program_);
    }
  }
  g_clear_object(&context_);
  if (library_) dlclose(library_);
}

GdkTexture *DroidVideo::draw(const void *buffer, int width, int height) {
  if (!buffer || width <= 0 || height <= 0) return nullptr;
  auto *native = native_(buffer);
  if (!native) return nullptr;
  Current bind(context_);
  auto dpy = reinterpret_cast<EGLDisplay>(display_);
  if (gdk_gl_context_get_current() != context_ || eglGetCurrentDisplay() != dpy) return nullptr;
  // Gralloc owns the planes, modifiers, strides, and the DMA-BUF handles.
  // Import its native image as-is, never reinterpret YV12 as linear RGBA.
  const EGLint attributes[] = {EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};
  auto image = eglCreateImageKHR(dpy, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, native, attributes);
  if (image == EGL_NO_IMAGE_KHR) return nullptr;
  glBindTexture(GL_TEXTURE_EXTERNAL_OES, external_);
  glEGLImageTargetTexture2DOES(GL_TEXTURE_EXTERNAL_OES, image);
  GLuint id = 0;
  glGenTextures(1, &id);
  glBindTexture(GL_TEXTURE_2D, id);
  glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, width, height);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, id, 0);
  bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && glGetError() == GL_NO_ERROR;
  if (ok) {
    glUseProgram(program_);
    glViewport(0, 0, width, height);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    // GstDroid can immediately reuse its slot after the caller drops the
    // last buffer reference. Finish sampling before handing that slot back.
    glFinish();
    ok = glGetError() == GL_NO_ERROR;
  }
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glBindTexture(GL_TEXTURE_2D, 0);
  eglDestroyImageKHR(dpy, image);
  if (!ok) {
    glDeleteTextures(1, &id);
    return nullptr;
  }
  auto *builder = gdk_gl_texture_builder_new();
  gdk_gl_texture_builder_set_context(builder, context_);
  gdk_gl_texture_builder_set_id(builder, id);
  gdk_gl_texture_builder_set_width(builder, width);
  gdk_gl_texture_builder_set_height(builder, height);
  gdk_gl_texture_builder_set_format(builder, GDK_MEMORY_R8G8B8A8_PREMULTIPLIED);
  auto *owner = new Output{GDK_GL_CONTEXT(g_object_ref(context_)), id};
  auto *texture = gdk_gl_texture_builder_build(builder, Output::release, owner);
  g_object_unref(builder);
  if (!texture) Output::release(owner);
  return texture;
}
