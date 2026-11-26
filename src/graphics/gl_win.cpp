#include "gl.hpp"
#if defined(_WIN32) && !defined(__CYGWIN__)
#include <stdexcept>
#include <string>

// Laptops with two GPUs read these exports of the game's executable. Without them
// NVIDIA and AMD drivers run it on the slower integrated one.
extern "C" {
__declspec(dllexport) extern const DWORD NvOptimusEnablement;
__declspec(dllexport) extern const DWORD AmdPowerXpressRequestHighPerformance;
const DWORD NvOptimusEnablement = 1;
const DWORD AmdPowerXpressRequestHighPerformance = 1;
}

namespace {
using Fn_glActiveTexture = void(APIENTRY*)(GLenum texture);
Fn_glActiveTexture pfn_glActiveTexture = nullptr;
using Fn_glAttachShader = void(APIENTRY*)(GLuint program, GLuint shader);
Fn_glAttachShader pfn_glAttachShader = nullptr;
using Fn_glBindBuffer = void(APIENTRY*)(GLenum target, GLuint buffer);
Fn_glBindBuffer pfn_glBindBuffer = nullptr;
using Fn_glBindFramebuffer = void(APIENTRY*)(GLenum target, GLuint framebuffer);
Fn_glBindFramebuffer pfn_glBindFramebuffer = nullptr;
using Fn_glBindRenderbuffer = void(APIENTRY*)(GLenum target, GLuint renderbuffer);
Fn_glBindRenderbuffer pfn_glBindRenderbuffer = nullptr;
using Fn_glBindSampler = void(APIENTRY*)(GLuint unit, GLuint sampler);
Fn_glBindSampler pfn_glBindSampler = nullptr;
using Fn_glBindVertexArray = void(APIENTRY*)(GLuint array);
Fn_glBindVertexArray pfn_glBindVertexArray = nullptr;
using Fn_glBlendEquationSeparate = void(APIENTRY*)(GLenum modeRGB, GLenum modeAlpha);
Fn_glBlendEquationSeparate pfn_glBlendEquationSeparate = nullptr;
using Fn_glBlendFuncSeparate = void(APIENTRY*)(GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha);
Fn_glBlendFuncSeparate pfn_glBlendFuncSeparate = nullptr;
using Fn_glBlitFramebuffer = void(APIENTRY*)(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter);
Fn_glBlitFramebuffer pfn_glBlitFramebuffer = nullptr;
using Fn_glBufferData = void(APIENTRY*)(GLenum target, GLsizeiptr size, const void* data, GLenum usage);
Fn_glBufferData pfn_glBufferData = nullptr;
using Fn_glCheckFramebufferStatus = GLenum(APIENTRY*)(GLenum target);
Fn_glCheckFramebufferStatus pfn_glCheckFramebufferStatus = nullptr;
using Fn_glCompileShader = void(APIENTRY*)(GLuint shader);
Fn_glCompileShader pfn_glCompileShader = nullptr;
using Fn_glCreateProgram = GLuint(APIENTRY*)(void);
Fn_glCreateProgram pfn_glCreateProgram = nullptr;
using Fn_glCreateShader = GLuint(APIENTRY*)(GLenum type);
Fn_glCreateShader pfn_glCreateShader = nullptr;
using Fn_glDeleteBuffers = void(APIENTRY*)(GLsizei n, const GLuint* buffers);
Fn_glDeleteBuffers pfn_glDeleteBuffers = nullptr;
using Fn_glDeleteFramebuffers = void(APIENTRY*)(GLsizei n, const GLuint* framebuffers);
Fn_glDeleteFramebuffers pfn_glDeleteFramebuffers = nullptr;
using Fn_glDeleteProgram = void(APIENTRY*)(GLuint program);
Fn_glDeleteProgram pfn_glDeleteProgram = nullptr;
using Fn_glDeleteRenderbuffers = void(APIENTRY*)(GLsizei n, const GLuint* renderbuffers);
Fn_glDeleteRenderbuffers pfn_glDeleteRenderbuffers = nullptr;
using Fn_glDeleteSamplers = void(APIENTRY*)(GLsizei count, const GLuint* samplers);
Fn_glDeleteSamplers pfn_glDeleteSamplers = nullptr;
using Fn_glDeleteShader = void(APIENTRY*)(GLuint shader);
Fn_glDeleteShader pfn_glDeleteShader = nullptr;
using Fn_glDeleteVertexArrays = void(APIENTRY*)(GLsizei n, const GLuint* arrays);
Fn_glDeleteVertexArrays pfn_glDeleteVertexArrays = nullptr;
using Fn_glDetachShader = void(APIENTRY*)(GLuint program, GLuint shader);
Fn_glDetachShader pfn_glDetachShader = nullptr;
using Fn_glDrawBuffers = void(APIENTRY*)(GLsizei n, const GLenum* bufs);
Fn_glDrawBuffers pfn_glDrawBuffers = nullptr;
using Fn_glDrawElementsInstanced = void(APIENTRY*)(GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instancecount);
Fn_glDrawElementsInstanced pfn_glDrawElementsInstanced = nullptr;
using Fn_glEnableVertexAttribArray = void(APIENTRY*)(GLuint index);
Fn_glEnableVertexAttribArray pfn_glEnableVertexAttribArray = nullptr;
using Fn_glFramebufferRenderbuffer = void(APIENTRY*)(GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer);
Fn_glFramebufferRenderbuffer pfn_glFramebufferRenderbuffer = nullptr;
using Fn_glFramebufferTexture2D = void(APIENTRY*)(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level);
Fn_glFramebufferTexture2D pfn_glFramebufferTexture2D = nullptr;
using Fn_glGenBuffers = void(APIENTRY*)(GLsizei n, GLuint* buffers);
Fn_glGenBuffers pfn_glGenBuffers = nullptr;
using Fn_glGenFramebuffers = void(APIENTRY*)(GLsizei n, GLuint* framebuffers);
Fn_glGenFramebuffers pfn_glGenFramebuffers = nullptr;
using Fn_glGenRenderbuffers = void(APIENTRY*)(GLsizei n, GLuint* renderbuffers);
Fn_glGenRenderbuffers pfn_glGenRenderbuffers = nullptr;
using Fn_glGenerateMipmap = void(APIENTRY*)(GLenum target);
Fn_glGenerateMipmap pfn_glGenerateMipmap = nullptr;
using Fn_glGenSamplers = void(APIENTRY*)(GLsizei count, GLuint* samplers);
Fn_glGenSamplers pfn_glGenSamplers = nullptr;
using Fn_glGenVertexArrays = void(APIENTRY*)(GLsizei n, GLuint* arrays);
Fn_glGenVertexArrays pfn_glGenVertexArrays = nullptr;
using Fn_glGetProgramInfoLog = void(APIENTRY*)(GLuint program, GLsizei bufSize, GLsizei* length, GLchar* infoLog);
Fn_glGetProgramInfoLog pfn_glGetProgramInfoLog = nullptr;
using Fn_glGetProgramiv = void(APIENTRY*)(GLuint program, GLenum pname, GLint* params);
Fn_glGetProgramiv pfn_glGetProgramiv = nullptr;
using Fn_glGetShaderInfoLog = void(APIENTRY*)(GLuint shader, GLsizei bufSize, GLsizei* length, GLchar* infoLog);
Fn_glGetShaderInfoLog pfn_glGetShaderInfoLog = nullptr;
using Fn_glGetShaderiv = void(APIENTRY*)(GLuint shader, GLenum pname, GLint* params);
Fn_glGetShaderiv pfn_glGetShaderiv = nullptr;
using Fn_glGetUniformLocation = GLint(APIENTRY*)(GLuint program, const GLchar* name);
Fn_glGetUniformLocation pfn_glGetUniformLocation = nullptr;
using Fn_glLinkProgram = void(APIENTRY*)(GLuint program);
Fn_glLinkProgram pfn_glLinkProgram = nullptr;
using Fn_glRenderbufferStorageMultisample = void(APIENTRY*)(GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height);
Fn_glRenderbufferStorageMultisample pfn_glRenderbufferStorageMultisample = nullptr;
using Fn_glRenderbufferStorage = void(APIENTRY*)(GLenum target, GLenum internalformat, GLsizei width, GLsizei height);
Fn_glRenderbufferStorage pfn_glRenderbufferStorage = nullptr;
using Fn_glCompressedTexImage2D = void(APIENTRY*)(GLenum target, GLint level, GLenum format, GLsizei width, GLsizei height, GLint border, GLsizei size, const void* data);
Fn_glCompressedTexImage2D pfn_glCompressedTexImage2D = nullptr;
using Fn_glCompressedTexSubImage2D = void(APIENTRY*)(GLenum target, GLint level, GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLsizei size, const void* data);
Fn_glCompressedTexSubImage2D pfn_glCompressedTexSubImage2D = nullptr;
using Fn_glSamplerParameteri = void(APIENTRY*)(GLuint sampler, GLenum pname, GLint param);
Fn_glSamplerParameteri pfn_glSamplerParameteri = nullptr;
using Fn_glShaderSource = void(APIENTRY*)(GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length);
Fn_glShaderSource pfn_glShaderSource = nullptr;
using Fn_glUniform1f = void(APIENTRY*)(GLint location, GLfloat v0);
Fn_glUniform1f pfn_glUniform1f = nullptr;
using Fn_glUniform1fv = void(APIENTRY*)(GLint location, GLsizei count, const GLfloat* value);
Fn_glUniform1fv pfn_glUniform1fv = nullptr;
using Fn_glUniform1i = void(APIENTRY*)(GLint location, GLint v0);
Fn_glUniform1i pfn_glUniform1i = nullptr;
using Fn_glUniform1iv = void(APIENTRY*)(GLint location, GLsizei count, const GLint* value);
Fn_glUniform1iv pfn_glUniform1iv = nullptr;
using Fn_glUniform2i = void(APIENTRY*)(GLint location, GLint v0, GLint v1);
Fn_glUniform2i pfn_glUniform2i = nullptr;
using Fn_glUniform2f = void(APIENTRY*)(GLint location, GLfloat v0, GLfloat v1);
Fn_glUniform2f pfn_glUniform2f = nullptr;
using Fn_glUniform2fv = void(APIENTRY*)(GLint location, GLsizei count, const GLfloat* value);
Fn_glUniform2fv pfn_glUniform2fv = nullptr;
using Fn_glUniform4f = void(APIENTRY*)(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3);
Fn_glUniform4f pfn_glUniform4f = nullptr;
using Fn_glUniform3f = void(APIENTRY*)(GLint location, GLfloat v0, GLfloat v1, GLfloat v2);
Fn_glUniform3f pfn_glUniform3f = nullptr;
using Fn_glUniform3fv = void(APIENTRY*)(GLint location, GLsizei count, const GLfloat* value);
Fn_glUniform3fv pfn_glUniform3fv = nullptr;
using Fn_glUniform4fv = void(APIENTRY*)(GLint location, GLsizei count, const GLfloat* value);
Fn_glUniform4fv pfn_glUniform4fv = nullptr;
using Fn_glUniformMatrix2fv = void(APIENTRY*)(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value);
Fn_glUniformMatrix2fv pfn_glUniformMatrix2fv = nullptr;
using Fn_glUniformMatrix3fv = void(APIENTRY*)(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value);
Fn_glUniformMatrix3fv pfn_glUniformMatrix3fv = nullptr;
using Fn_glUniformMatrix4fv = void(APIENTRY*)(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value);
Fn_glUniformMatrix4fv pfn_glUniformMatrix4fv = nullptr;
using Fn_glUseProgram = void(APIENTRY*)(GLuint program);
Fn_glUseProgram pfn_glUseProgram = nullptr;
using Fn_glVertexAttribDivisor = void(APIENTRY*)(GLuint index, GLuint divisor);
Fn_glVertexAttribDivisor pfn_glVertexAttribDivisor = nullptr;
using Fn_glVertexAttribPointer = void(APIENTRY*)(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer);
Fn_glVertexAttribPointer pfn_glVertexAttribPointer = nullptr;
using Fn_glBeginTransformFeedback = void(APIENTRY*)(GLenum mode);
Fn_glBeginTransformFeedback pfn_glBeginTransformFeedback = nullptr;
using Fn_glEndTransformFeedback = void(APIENTRY*)(void);
Fn_glEndTransformFeedback pfn_glEndTransformFeedback = nullptr;
using Fn_glTransformFeedbackVaryings = void(APIENTRY*)(GLuint program, GLsizei count, const GLchar* const* varyings, GLenum mode);
Fn_glTransformFeedbackVaryings pfn_glTransformFeedbackVaryings = nullptr;
using Fn_glBindBufferBase = void(APIENTRY*)(GLenum target, GLuint index, GLuint buffer);
Fn_glBindBufferBase pfn_glBindBufferBase = nullptr;
using Fn_glBufferSubData = void(APIENTRY*)(GLenum target, GLintptr offset, GLsizeiptr size, const void* data);
Fn_glBufferSubData pfn_glBufferSubData = nullptr;
using Fn_glDrawArraysInstanced = void(APIENTRY*)(GLenum mode, GLint first, GLsizei count, GLsizei instancecount);
Fn_glDrawArraysInstanced pfn_glDrawArraysInstanced = nullptr;
using Fn_glMapBufferRange = void*(APIENTRY*)(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access);
Fn_glMapBufferRange pfn_glMapBufferRange = nullptr;
using Fn_glUnmapBuffer = GLboolean(APIENTRY*)(GLenum target);
Fn_glUnmapBuffer pfn_glUnmapBuffer = nullptr;
using Fn_glFenceSync = GLsync(APIENTRY*)(GLenum condition, GLbitfield flags);
Fn_glFenceSync pfn_glFenceSync = nullptr;
using Fn_glClientWaitSync = GLenum(APIENTRY*)(GLsync sync, GLbitfield flags, GLuint64 timeout);
Fn_glClientWaitSync pfn_glClientWaitSync = nullptr;
using Fn_glDeleteSync = void(APIENTRY*)(GLsync sync);
Fn_glDeleteSync pfn_glDeleteSync = nullptr;
using Fn_glVertexAttribIPointer = void(APIENTRY*)(GLuint index, GLint size, GLenum type, GLsizei stride, const void* pointer);
Fn_glVertexAttribIPointer pfn_glVertexAttribIPointer = nullptr;
using Fn_glUniform3i = void(APIENTRY*)(GLint location, GLint v0, GLint v1, GLint v2);
Fn_glUniform3i pfn_glUniform3i = nullptr;
using Fn_glGetUniformBlockIndex = GLuint(APIENTRY*)(GLuint program, const GLchar* name);
Fn_glGetUniformBlockIndex pfn_glGetUniformBlockIndex = nullptr;
using Fn_glUniformBlockBinding = void(APIENTRY*)(GLuint program, GLuint index, GLuint binding);
Fn_glUniformBlockBinding pfn_glUniformBlockBinding = nullptr;
using Fn_glGenQueries = void(APIENTRY*)(GLsizei n, GLuint* ids);
Fn_glGenQueries pfn_glGenQueries = nullptr;
using Fn_glDeleteQueries = void(APIENTRY*)(GLsizei n, const GLuint* ids);
Fn_glDeleteQueries pfn_glDeleteQueries = nullptr;
using Fn_glBeginQuery = void(APIENTRY*)(GLenum target, GLuint id);
Fn_glBeginQuery pfn_glBeginQuery = nullptr;
using Fn_glEndQuery = void(APIENTRY*)(GLenum target);
Fn_glEndQuery pfn_glEndQuery = nullptr;
using Fn_glGetQueryObjectuiv = void(APIENTRY*)(GLuint id, GLenum name, GLuint* value);
Fn_glGetQueryObjectuiv pfn_glGetQueryObjectuiv = nullptr;

void* requireProc(const char* name) {
    void* proc = reinterpret_cast<void*>(SDL_GL_GetProcAddress(name));
    if (!proc) throw std::runtime_error(std::string("OpenGL entry point unavailable: ") + name);
    return proc;
}
} // namespace

void castrelLoadGL() {
    pfn_glActiveTexture = reinterpret_cast<Fn_glActiveTexture>(requireProc("glActiveTexture"));
    pfn_glAttachShader = reinterpret_cast<Fn_glAttachShader>(requireProc("glAttachShader"));
    pfn_glBindBuffer = reinterpret_cast<Fn_glBindBuffer>(requireProc("glBindBuffer"));
    pfn_glBindFramebuffer = reinterpret_cast<Fn_glBindFramebuffer>(requireProc("glBindFramebuffer"));
    pfn_glBindRenderbuffer = reinterpret_cast<Fn_glBindRenderbuffer>(requireProc("glBindRenderbuffer"));
    pfn_glBindSampler = reinterpret_cast<Fn_glBindSampler>(requireProc("glBindSampler"));
    pfn_glBindVertexArray = reinterpret_cast<Fn_glBindVertexArray>(requireProc("glBindVertexArray"));
    pfn_glBlendEquationSeparate = reinterpret_cast<Fn_glBlendEquationSeparate>(requireProc("glBlendEquationSeparate"));
    pfn_glBlendFuncSeparate = reinterpret_cast<Fn_glBlendFuncSeparate>(requireProc("glBlendFuncSeparate"));
    pfn_glBlitFramebuffer = reinterpret_cast<Fn_glBlitFramebuffer>(requireProc("glBlitFramebuffer"));
    pfn_glBufferData = reinterpret_cast<Fn_glBufferData>(requireProc("glBufferData"));
    pfn_glCheckFramebufferStatus = reinterpret_cast<Fn_glCheckFramebufferStatus>(requireProc("glCheckFramebufferStatus"));
    pfn_glCompileShader = reinterpret_cast<Fn_glCompileShader>(requireProc("glCompileShader"));
    pfn_glCreateProgram = reinterpret_cast<Fn_glCreateProgram>(requireProc("glCreateProgram"));
    pfn_glCreateShader = reinterpret_cast<Fn_glCreateShader>(requireProc("glCreateShader"));
    pfn_glDeleteBuffers = reinterpret_cast<Fn_glDeleteBuffers>(requireProc("glDeleteBuffers"));
    pfn_glDeleteFramebuffers = reinterpret_cast<Fn_glDeleteFramebuffers>(requireProc("glDeleteFramebuffers"));
    pfn_glDeleteProgram = reinterpret_cast<Fn_glDeleteProgram>(requireProc("glDeleteProgram"));
    pfn_glDeleteRenderbuffers = reinterpret_cast<Fn_glDeleteRenderbuffers>(requireProc("glDeleteRenderbuffers"));
    pfn_glDeleteSamplers = reinterpret_cast<Fn_glDeleteSamplers>(requireProc("glDeleteSamplers"));
    pfn_glDeleteShader = reinterpret_cast<Fn_glDeleteShader>(requireProc("glDeleteShader"));
    pfn_glDeleteVertexArrays = reinterpret_cast<Fn_glDeleteVertexArrays>(requireProc("glDeleteVertexArrays"));
    pfn_glDetachShader = reinterpret_cast<Fn_glDetachShader>(requireProc("glDetachShader"));
    pfn_glDrawBuffers = reinterpret_cast<Fn_glDrawBuffers>(requireProc("glDrawBuffers"));
    pfn_glDrawElementsInstanced = reinterpret_cast<Fn_glDrawElementsInstanced>(requireProc("glDrawElementsInstanced"));
    pfn_glEnableVertexAttribArray = reinterpret_cast<Fn_glEnableVertexAttribArray>(requireProc("glEnableVertexAttribArray"));
    pfn_glFramebufferRenderbuffer = reinterpret_cast<Fn_glFramebufferRenderbuffer>(requireProc("glFramebufferRenderbuffer"));
    pfn_glFramebufferTexture2D = reinterpret_cast<Fn_glFramebufferTexture2D>(requireProc("glFramebufferTexture2D"));
    pfn_glGenBuffers = reinterpret_cast<Fn_glGenBuffers>(requireProc("glGenBuffers"));
    pfn_glGenFramebuffers = reinterpret_cast<Fn_glGenFramebuffers>(requireProc("glGenFramebuffers"));
    pfn_glGenRenderbuffers = reinterpret_cast<Fn_glGenRenderbuffers>(requireProc("glGenRenderbuffers"));
    pfn_glGenerateMipmap = reinterpret_cast<Fn_glGenerateMipmap>(requireProc("glGenerateMipmap"));
    pfn_glGenSamplers = reinterpret_cast<Fn_glGenSamplers>(requireProc("glGenSamplers"));
    pfn_glGenVertexArrays = reinterpret_cast<Fn_glGenVertexArrays>(requireProc("glGenVertexArrays"));
    pfn_glGetProgramInfoLog = reinterpret_cast<Fn_glGetProgramInfoLog>(requireProc("glGetProgramInfoLog"));
    pfn_glGetProgramiv = reinterpret_cast<Fn_glGetProgramiv>(requireProc("glGetProgramiv"));
    pfn_glGetShaderInfoLog = reinterpret_cast<Fn_glGetShaderInfoLog>(requireProc("glGetShaderInfoLog"));
    pfn_glGetShaderiv = reinterpret_cast<Fn_glGetShaderiv>(requireProc("glGetShaderiv"));
    pfn_glGetUniformLocation = reinterpret_cast<Fn_glGetUniformLocation>(requireProc("glGetUniformLocation"));
    pfn_glLinkProgram = reinterpret_cast<Fn_glLinkProgram>(requireProc("glLinkProgram"));
    pfn_glRenderbufferStorageMultisample = reinterpret_cast<Fn_glRenderbufferStorageMultisample>(requireProc("glRenderbufferStorageMultisample"));
    pfn_glRenderbufferStorage = reinterpret_cast<Fn_glRenderbufferStorage>(requireProc("glRenderbufferStorage"));
    pfn_glCompressedTexImage2D = reinterpret_cast<Fn_glCompressedTexImage2D>(requireProc("glCompressedTexImage2D"));
    pfn_glCompressedTexSubImage2D = reinterpret_cast<Fn_glCompressedTexSubImage2D>(requireProc("glCompressedTexSubImage2D"));
    pfn_glSamplerParameteri = reinterpret_cast<Fn_glSamplerParameteri>(requireProc("glSamplerParameteri"));
    pfn_glShaderSource = reinterpret_cast<Fn_glShaderSource>(requireProc("glShaderSource"));
    pfn_glUniform1f = reinterpret_cast<Fn_glUniform1f>(requireProc("glUniform1f"));
    pfn_glUniform1fv = reinterpret_cast<Fn_glUniform1fv>(requireProc("glUniform1fv"));
    pfn_glUniform1i = reinterpret_cast<Fn_glUniform1i>(requireProc("glUniform1i"));
    pfn_glUniform1iv = reinterpret_cast<Fn_glUniform1iv>(requireProc("glUniform1iv"));
    pfn_glUniform2i = reinterpret_cast<Fn_glUniform2i>(requireProc("glUniform2i"));
    pfn_glUniform2f = reinterpret_cast<Fn_glUniform2f>(requireProc("glUniform2f"));
    pfn_glUniform2fv = reinterpret_cast<Fn_glUniform2fv>(requireProc("glUniform2fv"));
    pfn_glUniform4f = reinterpret_cast<Fn_glUniform4f>(requireProc("glUniform4f"));
    pfn_glUniform3f = reinterpret_cast<Fn_glUniform3f>(requireProc("glUniform3f"));
    pfn_glUniform3fv = reinterpret_cast<Fn_glUniform3fv>(requireProc("glUniform3fv"));
    pfn_glUniform4fv = reinterpret_cast<Fn_glUniform4fv>(requireProc("glUniform4fv"));
    pfn_glUniformMatrix2fv = reinterpret_cast<Fn_glUniformMatrix2fv>(requireProc("glUniformMatrix2fv"));
    pfn_glUniformMatrix3fv = reinterpret_cast<Fn_glUniformMatrix3fv>(requireProc("glUniformMatrix3fv"));
    pfn_glUniformMatrix4fv = reinterpret_cast<Fn_glUniformMatrix4fv>(requireProc("glUniformMatrix4fv"));
    pfn_glUseProgram = reinterpret_cast<Fn_glUseProgram>(requireProc("glUseProgram"));
    pfn_glVertexAttribDivisor = reinterpret_cast<Fn_glVertexAttribDivisor>(requireProc("glVertexAttribDivisor"));
    pfn_glVertexAttribPointer = reinterpret_cast<Fn_glVertexAttribPointer>(requireProc("glVertexAttribPointer"));
    pfn_glBeginTransformFeedback = reinterpret_cast<Fn_glBeginTransformFeedback>(requireProc("glBeginTransformFeedback"));
    pfn_glEndTransformFeedback = reinterpret_cast<Fn_glEndTransformFeedback>(requireProc("glEndTransformFeedback"));
    pfn_glTransformFeedbackVaryings = reinterpret_cast<Fn_glTransformFeedbackVaryings>(requireProc("glTransformFeedbackVaryings"));
    pfn_glBindBufferBase = reinterpret_cast<Fn_glBindBufferBase>(requireProc("glBindBufferBase"));
    pfn_glBufferSubData = reinterpret_cast<Fn_glBufferSubData>(requireProc("glBufferSubData"));
    pfn_glDrawArraysInstanced = reinterpret_cast<Fn_glDrawArraysInstanced>(requireProc("glDrawArraysInstanced"));
    pfn_glMapBufferRange = reinterpret_cast<Fn_glMapBufferRange>(requireProc("glMapBufferRange"));
    pfn_glUnmapBuffer = reinterpret_cast<Fn_glUnmapBuffer>(requireProc("glUnmapBuffer"));
    pfn_glFenceSync = reinterpret_cast<Fn_glFenceSync>(requireProc("glFenceSync"));
    pfn_glClientWaitSync = reinterpret_cast<Fn_glClientWaitSync>(requireProc("glClientWaitSync"));
    pfn_glDeleteSync = reinterpret_cast<Fn_glDeleteSync>(requireProc("glDeleteSync"));
    pfn_glVertexAttribIPointer = reinterpret_cast<Fn_glVertexAttribIPointer>(requireProc("glVertexAttribIPointer"));
    pfn_glUniform3i = reinterpret_cast<Fn_glUniform3i>(requireProc("glUniform3i"));
    pfn_glGetQueryObjectuiv = reinterpret_cast<Fn_glGetQueryObjectuiv>(requireProc("glGetQueryObjectuiv"));
    pfn_glEndQuery = reinterpret_cast<Fn_glEndQuery>(requireProc("glEndQuery"));
    pfn_glBeginQuery = reinterpret_cast<Fn_glBeginQuery>(requireProc("glBeginQuery"));
    pfn_glDeleteQueries = reinterpret_cast<Fn_glDeleteQueries>(requireProc("glDeleteQueries"));
    pfn_glGenQueries = reinterpret_cast<Fn_glGenQueries>(requireProc("glGenQueries"));
    pfn_glUniformBlockBinding = reinterpret_cast<Fn_glUniformBlockBinding>(requireProc("glUniformBlockBinding"));
    pfn_glGetUniformBlockIndex = reinterpret_cast<Fn_glGetUniformBlockIndex>(requireProc("glGetUniformBlockIndex"));
}

void APIENTRY castrel_glActiveTexture(GLenum texture) { pfn_glActiveTexture(texture); }
void APIENTRY castrel_glAttachShader(GLuint program, GLuint shader) { pfn_glAttachShader(program, shader); }
void APIENTRY castrel_glBindBuffer(GLenum target, GLuint buffer) { pfn_glBindBuffer(target, buffer); }
void APIENTRY castrel_glBindFramebuffer(GLenum target, GLuint framebuffer) { pfn_glBindFramebuffer(target, framebuffer); }
void APIENTRY castrel_glBindRenderbuffer(GLenum target, GLuint renderbuffer) { pfn_glBindRenderbuffer(target, renderbuffer); }
void APIENTRY castrel_glBindSampler(GLuint unit, GLuint sampler) { pfn_glBindSampler(unit, sampler); }
void APIENTRY castrel_glBindVertexArray(GLuint array) { pfn_glBindVertexArray(array); }
void APIENTRY castrel_glBlendEquationSeparate(GLenum modeRGB, GLenum modeAlpha) { pfn_glBlendEquationSeparate(modeRGB, modeAlpha); }
void APIENTRY castrel_glBlendFuncSeparate(GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha) { pfn_glBlendFuncSeparate(sfactorRGB, dfactorRGB, sfactorAlpha, dfactorAlpha); }
void APIENTRY castrel_glBlitFramebuffer(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter) { pfn_glBlitFramebuffer(srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX1, dstY1, mask, filter); }
void APIENTRY castrel_glBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage) { pfn_glBufferData(target, size, data, usage); }
GLenum APIENTRY castrel_glCheckFramebufferStatus(GLenum target) { return pfn_glCheckFramebufferStatus(target); }
void APIENTRY castrel_glCompileShader(GLuint shader) { pfn_glCompileShader(shader); }
GLuint APIENTRY castrel_glCreateProgram(void) { return pfn_glCreateProgram(); }
GLuint APIENTRY castrel_glCreateShader(GLenum type) { return pfn_glCreateShader(type); }
void APIENTRY castrel_glDeleteBuffers(GLsizei n, const GLuint* buffers) { pfn_glDeleteBuffers(n, buffers); }
void APIENTRY castrel_glDeleteFramebuffers(GLsizei n, const GLuint* framebuffers) { pfn_glDeleteFramebuffers(n, framebuffers); }
void APIENTRY castrel_glDeleteProgram(GLuint program) { pfn_glDeleteProgram(program); }
void APIENTRY castrel_glDeleteRenderbuffers(GLsizei n, const GLuint* renderbuffers) { pfn_glDeleteRenderbuffers(n, renderbuffers); }
void APIENTRY castrel_glDeleteSamplers(GLsizei count, const GLuint* samplers) { pfn_glDeleteSamplers(count, samplers); }
void APIENTRY castrel_glDeleteShader(GLuint shader) { pfn_glDeleteShader(shader); }
void APIENTRY castrel_glDeleteVertexArrays(GLsizei n, const GLuint* arrays) { pfn_glDeleteVertexArrays(n, arrays); }
void APIENTRY castrel_glDetachShader(GLuint program, GLuint shader) { pfn_glDetachShader(program, shader); }
void APIENTRY castrel_glDrawBuffers(GLsizei n, const GLenum* bufs) { pfn_glDrawBuffers(n, bufs); }
void APIENTRY castrel_glDrawElementsInstanced(GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instancecount) { pfn_glDrawElementsInstanced(mode, count, type, indices, instancecount); }
void APIENTRY castrel_glEnableVertexAttribArray(GLuint index) { pfn_glEnableVertexAttribArray(index); }
void APIENTRY castrel_glFramebufferRenderbuffer(GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer) { pfn_glFramebufferRenderbuffer(target, attachment, renderbuffertarget, renderbuffer); }
void APIENTRY castrel_glFramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level) { pfn_glFramebufferTexture2D(target, attachment, textarget, texture, level); }
void APIENTRY castrel_glGenBuffers(GLsizei n, GLuint* buffers) { pfn_glGenBuffers(n, buffers); }
void APIENTRY castrel_glGenFramebuffers(GLsizei n, GLuint* framebuffers) { pfn_glGenFramebuffers(n, framebuffers); }
void APIENTRY castrel_glGenRenderbuffers(GLsizei n, GLuint* renderbuffers) { pfn_glGenRenderbuffers(n, renderbuffers); }
void APIENTRY castrel_glGenerateMipmap(GLenum target) { pfn_glGenerateMipmap(target); }
void APIENTRY castrel_glGenSamplers(GLsizei count, GLuint* samplers) { pfn_glGenSamplers(count, samplers); }
void APIENTRY castrel_glGenVertexArrays(GLsizei n, GLuint* arrays) { pfn_glGenVertexArrays(n, arrays); }
void APIENTRY castrel_glGetProgramInfoLog(GLuint program, GLsizei bufSize, GLsizei* length, GLchar* infoLog) { pfn_glGetProgramInfoLog(program, bufSize, length, infoLog); }
void APIENTRY castrel_glGetProgramiv(GLuint program, GLenum pname, GLint* params) { pfn_glGetProgramiv(program, pname, params); }
void APIENTRY castrel_glGetShaderInfoLog(GLuint shader, GLsizei bufSize, GLsizei* length, GLchar* infoLog) { pfn_glGetShaderInfoLog(shader, bufSize, length, infoLog); }
void APIENTRY castrel_glGetShaderiv(GLuint shader, GLenum pname, GLint* params) { pfn_glGetShaderiv(shader, pname, params); }
GLint APIENTRY castrel_glGetUniformLocation(GLuint program, const GLchar* name) { return pfn_glGetUniformLocation(program, name); }
void APIENTRY castrel_glLinkProgram(GLuint program) { pfn_glLinkProgram(program); }
void APIENTRY castrel_glRenderbufferStorageMultisample(GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height) { pfn_glRenderbufferStorageMultisample(target, samples, internalformat, width, height); }
void APIENTRY castrel_glRenderbufferStorage(GLenum target, GLenum internalformat, GLsizei width, GLsizei height) { pfn_glRenderbufferStorage(target, internalformat, width, height); }
void APIENTRY castrel_glCompressedTexImage2D(GLenum target, GLint level, GLenum format, GLsizei width, GLsizei height, GLint border, GLsizei size, const void* data) { pfn_glCompressedTexImage2D(target, level, format, width, height, border, size, data); }
void APIENTRY castrel_glCompressedTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLsizei size, const void* data) { pfn_glCompressedTexSubImage2D(target, level, x, y, width, height, format, size, data); }
void APIENTRY castrel_glSamplerParameteri(GLuint sampler, GLenum pname, GLint param) { pfn_glSamplerParameteri(sampler, pname, param); }
void APIENTRY castrel_glShaderSource(GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length) { pfn_glShaderSource(shader, count, string, length); }
void APIENTRY castrel_glUniform1f(GLint location, GLfloat v0) { pfn_glUniform1f(location, v0); }
void APIENTRY castrel_glUniform1fv(GLint location, GLsizei count, const GLfloat* value) { pfn_glUniform1fv(location, count, value); }
void APIENTRY castrel_glUniform1i(GLint location, GLint v0) { pfn_glUniform1i(location, v0); }
void APIENTRY castrel_glUniform1iv(GLint location, GLsizei count, const GLint* value) { pfn_glUniform1iv(location, count, value); }
void APIENTRY castrel_glUniform2i(GLint location, GLint v0, GLint v1) { pfn_glUniform2i(location, v0, v1); }
void APIENTRY castrel_glUniform2f(GLint location, GLfloat v0, GLfloat v1) { pfn_glUniform2f(location, v0, v1); }
void APIENTRY castrel_glUniform2fv(GLint location, GLsizei count, const GLfloat* value) { pfn_glUniform2fv(location, count, value); }
void APIENTRY castrel_glUniform4f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3) { pfn_glUniform4f(location, v0, v1, v2, v3); }
void APIENTRY castrel_glUniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2) { pfn_glUniform3f(location, v0, v1, v2); }
void APIENTRY castrel_glUniform3fv(GLint location, GLsizei count, const GLfloat* value) { pfn_glUniform3fv(location, count, value); }
void APIENTRY castrel_glUniform4fv(GLint location, GLsizei count, const GLfloat* value) { pfn_glUniform4fv(location, count, value); }
void APIENTRY castrel_glUniformMatrix2fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value) { pfn_glUniformMatrix2fv(location, count, transpose, value); }
void APIENTRY castrel_glUniformMatrix3fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value) { pfn_glUniformMatrix3fv(location, count, transpose, value); }
void APIENTRY castrel_glUniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value) { pfn_glUniformMatrix4fv(location, count, transpose, value); }
void APIENTRY castrel_glUseProgram(GLuint program) { pfn_glUseProgram(program); }
void APIENTRY castrel_glVertexAttribDivisor(GLuint index, GLuint divisor) { pfn_glVertexAttribDivisor(index, divisor); }
void APIENTRY castrel_glVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer) { pfn_glVertexAttribPointer(index, size, type, normalized, stride, pointer); }
void APIENTRY castrel_glBeginTransformFeedback(GLenum mode) { pfn_glBeginTransformFeedback(mode); }
void APIENTRY castrel_glEndTransformFeedback(void) { pfn_glEndTransformFeedback(); }
void APIENTRY castrel_glTransformFeedbackVaryings(GLuint program, GLsizei count, const GLchar* const* varyings, GLenum mode) { pfn_glTransformFeedbackVaryings(program, count, varyings, mode); }
void APIENTRY castrel_glBindBufferBase(GLenum target, GLuint index, GLuint buffer) { pfn_glBindBufferBase(target, index, buffer); }
void APIENTRY castrel_glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data) { pfn_glBufferSubData(target, offset, size, data); }
void APIENTRY castrel_glDrawArraysInstanced(GLenum mode, GLint first, GLsizei count, GLsizei instancecount) { pfn_glDrawArraysInstanced(mode, first, count, instancecount); }
void* APIENTRY castrel_glMapBufferRange(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access) { return pfn_glMapBufferRange(target, offset, length, access); }
GLboolean APIENTRY castrel_glUnmapBuffer(GLenum target) { return pfn_glUnmapBuffer(target); }
GLsync APIENTRY castrel_glFenceSync(GLenum condition, GLbitfield flags) { return pfn_glFenceSync(condition, flags); }
GLenum APIENTRY castrel_glClientWaitSync(GLsync sync, GLbitfield flags, GLuint64 timeout) { return pfn_glClientWaitSync(sync, flags, timeout); }
void APIENTRY castrel_glDeleteSync(GLsync sync) { pfn_glDeleteSync(sync); }
void APIENTRY castrel_glVertexAttribIPointer(GLuint index, GLint size, GLenum type, GLsizei stride, const void* pointer) { pfn_glVertexAttribIPointer(index, size, type, stride, pointer); }
void APIENTRY castrel_glUniform3i(GLint location, GLint v0, GLint v1, GLint v2) { pfn_glUniform3i(location, v0, v1, v2); }
void APIENTRY castrel_glGetQueryObjectuiv(GLuint id, GLenum name, GLuint* value) { pfn_glGetQueryObjectuiv(id, name, value); }
void APIENTRY castrel_glEndQuery(GLenum target) { pfn_glEndQuery(target); }
void APIENTRY castrel_glBeginQuery(GLenum target, GLuint id) { pfn_glBeginQuery(target, id); }
void APIENTRY castrel_glDeleteQueries(GLsizei n, const GLuint* ids) { pfn_glDeleteQueries(n, ids); }
void APIENTRY castrel_glGenQueries(GLsizei n, GLuint* ids) { pfn_glGenQueries(n, ids); }
void APIENTRY castrel_glUniformBlockBinding(GLuint program, GLuint index, GLuint binding) { pfn_glUniformBlockBinding(program, index, binding); }
GLuint APIENTRY castrel_glGetUniformBlockIndex(GLuint program, const GLchar* name) { return pfn_glGetUniformBlockIndex(program, name); }
#endif
