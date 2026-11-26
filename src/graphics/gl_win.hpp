#pragma once
// Windows opengl32 exports only OpenGL 1.1. Load the entry points Castrel uses
// after the context exists, and call them through functions with stable addresses
// so GL object helpers can still take those names as template arguments.
#if defined(_WIN32) && !defined(__CYGWIN__)

void APIENTRY castrel_glActiveTexture(GLenum texture);
#define glActiveTexture castrel_glActiveTexture
void APIENTRY castrel_glAttachShader(GLuint program, GLuint shader);
#define glAttachShader castrel_glAttachShader
void APIENTRY castrel_glBindBuffer(GLenum target, GLuint buffer);
#define glBindBuffer castrel_glBindBuffer
void APIENTRY castrel_glBindFramebuffer(GLenum target, GLuint framebuffer);
#define glBindFramebuffer castrel_glBindFramebuffer
void APIENTRY castrel_glBindRenderbuffer(GLenum target, GLuint renderbuffer);
#define glBindRenderbuffer castrel_glBindRenderbuffer
void APIENTRY castrel_glBindSampler(GLuint unit, GLuint sampler);
#define glBindSampler castrel_glBindSampler
void APIENTRY castrel_glBindVertexArray(GLuint array);
#define glBindVertexArray castrel_glBindVertexArray
void APIENTRY castrel_glBlendEquationSeparate(GLenum modeRGB, GLenum modeAlpha);
#define glBlendEquationSeparate castrel_glBlendEquationSeparate
void APIENTRY castrel_glBlendFuncSeparate(GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha);
#define glBlendFuncSeparate castrel_glBlendFuncSeparate
void APIENTRY castrel_glBlitFramebuffer(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter);
#define glBlitFramebuffer castrel_glBlitFramebuffer
void APIENTRY castrel_glBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage);
#define glBufferData castrel_glBufferData
GLenum APIENTRY castrel_glCheckFramebufferStatus(GLenum target);
#define glCheckFramebufferStatus castrel_glCheckFramebufferStatus
void APIENTRY castrel_glCompileShader(GLuint shader);
#define glCompileShader castrel_glCompileShader
GLuint APIENTRY castrel_glCreateProgram(void);
#define glCreateProgram castrel_glCreateProgram
GLuint APIENTRY castrel_glCreateShader(GLenum type);
#define glCreateShader castrel_glCreateShader
void APIENTRY castrel_glDeleteBuffers(GLsizei n, const GLuint* buffers);
#define glDeleteBuffers castrel_glDeleteBuffers
void APIENTRY castrel_glDeleteFramebuffers(GLsizei n, const GLuint* framebuffers);
#define glDeleteFramebuffers castrel_glDeleteFramebuffers
void APIENTRY castrel_glDeleteProgram(GLuint program);
#define glDeleteProgram castrel_glDeleteProgram
void APIENTRY castrel_glDeleteRenderbuffers(GLsizei n, const GLuint* renderbuffers);
#define glDeleteRenderbuffers castrel_glDeleteRenderbuffers
void APIENTRY castrel_glDeleteSamplers(GLsizei count, const GLuint* samplers);
#define glDeleteSamplers castrel_glDeleteSamplers
void APIENTRY castrel_glDeleteShader(GLuint shader);
#define glDeleteShader castrel_glDeleteShader
void APIENTRY castrel_glDeleteVertexArrays(GLsizei n, const GLuint* arrays);
#define glDeleteVertexArrays castrel_glDeleteVertexArrays
void APIENTRY castrel_glDetachShader(GLuint program, GLuint shader);
#define glDetachShader castrel_glDetachShader
void APIENTRY castrel_glDrawBuffers(GLsizei n, const GLenum* bufs);
#define glDrawBuffers castrel_glDrawBuffers
void APIENTRY castrel_glDrawElementsInstanced(GLenum mode, GLsizei count, GLenum type, const void* indices, GLsizei instancecount);
#define glDrawElementsInstanced castrel_glDrawElementsInstanced
void APIENTRY castrel_glEnableVertexAttribArray(GLuint index);
#define glEnableVertexAttribArray castrel_glEnableVertexAttribArray
void APIENTRY castrel_glFramebufferRenderbuffer(GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer);
#define glFramebufferRenderbuffer castrel_glFramebufferRenderbuffer
void APIENTRY castrel_glFramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level);
#define glFramebufferTexture2D castrel_glFramebufferTexture2D
void APIENTRY castrel_glGenBuffers(GLsizei n, GLuint* buffers);
#define glGenBuffers castrel_glGenBuffers
void APIENTRY castrel_glGenFramebuffers(GLsizei n, GLuint* framebuffers);
#define glGenFramebuffers castrel_glGenFramebuffers
void APIENTRY castrel_glGenRenderbuffers(GLsizei n, GLuint* renderbuffers);
#define glGenRenderbuffers castrel_glGenRenderbuffers
void APIENTRY castrel_glGenerateMipmap(GLenum target);
#define glGenerateMipmap castrel_glGenerateMipmap
void APIENTRY castrel_glGenSamplers(GLsizei count, GLuint* samplers);
#define glGenSamplers castrel_glGenSamplers
void APIENTRY castrel_glGenVertexArrays(GLsizei n, GLuint* arrays);
#define glGenVertexArrays castrel_glGenVertexArrays
void APIENTRY castrel_glGetProgramInfoLog(GLuint program, GLsizei bufSize, GLsizei* length, GLchar* infoLog);
#define glGetProgramInfoLog castrel_glGetProgramInfoLog
void APIENTRY castrel_glGetProgramiv(GLuint program, GLenum pname, GLint* params);
#define glGetProgramiv castrel_glGetProgramiv
void APIENTRY castrel_glGetShaderInfoLog(GLuint shader, GLsizei bufSize, GLsizei* length, GLchar* infoLog);
#define glGetShaderInfoLog castrel_glGetShaderInfoLog
void APIENTRY castrel_glGetShaderiv(GLuint shader, GLenum pname, GLint* params);
#define glGetShaderiv castrel_glGetShaderiv
GLint APIENTRY castrel_glGetUniformLocation(GLuint program, const GLchar* name);
#define glGetUniformLocation castrel_glGetUniformLocation
void APIENTRY castrel_glLinkProgram(GLuint program);
#define glLinkProgram castrel_glLinkProgram
void APIENTRY castrel_glRenderbufferStorageMultisample(GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height);
#define glRenderbufferStorageMultisample castrel_glRenderbufferStorageMultisample
void APIENTRY castrel_glRenderbufferStorage(GLenum target, GLenum internalformat, GLsizei width, GLsizei height);
#define glRenderbufferStorage castrel_glRenderbufferStorage
void APIENTRY castrel_glCompressedTexImage2D(GLenum target, GLint level, GLenum format, GLsizei width, GLsizei height, GLint border, GLsizei size, const void* data);
#define glCompressedTexImage2D castrel_glCompressedTexImage2D
void APIENTRY castrel_glCompressedTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLsizei size, const void* data);
#define glCompressedTexSubImage2D castrel_glCompressedTexSubImage2D
void APIENTRY castrel_glSamplerParameteri(GLuint sampler, GLenum pname, GLint param);
#define glSamplerParameteri castrel_glSamplerParameteri
void APIENTRY castrel_glShaderSource(GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length);
#define glShaderSource castrel_glShaderSource
void APIENTRY castrel_glUniform1f(GLint location, GLfloat v0);
#define glUniform1f castrel_glUniform1f
void APIENTRY castrel_glUniform1fv(GLint location, GLsizei count, const GLfloat* value);
#define glUniform1fv castrel_glUniform1fv
void APIENTRY castrel_glUniform1i(GLint location, GLint v0);
#define glUniform1i castrel_glUniform1i
void APIENTRY castrel_glUniform1iv(GLint location, GLsizei count, const GLint* value);
#define glUniform1iv castrel_glUniform1iv
void APIENTRY castrel_glUniform2i(GLint location, GLint v0, GLint v1);
#define glUniform2i castrel_glUniform2i
void APIENTRY castrel_glUniform2f(GLint location, GLfloat v0, GLfloat v1);
#define glUniform2f castrel_glUniform2f
void APIENTRY castrel_glUniform2fv(GLint location, GLsizei count, const GLfloat* value);
#define glUniform2fv castrel_glUniform2fv
void APIENTRY castrel_glUniform4f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3);
#define glUniform4f castrel_glUniform4f
void APIENTRY castrel_glUniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2);
#define glUniform3f castrel_glUniform3f
void APIENTRY castrel_glUniform3fv(GLint location, GLsizei count, const GLfloat* value);
#define glUniform3fv castrel_glUniform3fv
void APIENTRY castrel_glUniform4fv(GLint location, GLsizei count, const GLfloat* value);
#define glUniform4fv castrel_glUniform4fv
void APIENTRY castrel_glUniformMatrix2fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value);
#define glUniformMatrix2fv castrel_glUniformMatrix2fv
void APIENTRY castrel_glUniformMatrix3fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value);
#define glUniformMatrix3fv castrel_glUniformMatrix3fv
void APIENTRY castrel_glUniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value);
#define glUniformMatrix4fv castrel_glUniformMatrix4fv
void APIENTRY castrel_glUseProgram(GLuint program);
#define glUseProgram castrel_glUseProgram
void APIENTRY castrel_glVertexAttribDivisor(GLuint index, GLuint divisor);
#define glVertexAttribDivisor castrel_glVertexAttribDivisor
void APIENTRY castrel_glVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer);
#define glVertexAttribPointer castrel_glVertexAttribPointer
void APIENTRY castrel_glBeginTransformFeedback(GLenum mode);
#define glBeginTransformFeedback castrel_glBeginTransformFeedback
void APIENTRY castrel_glEndTransformFeedback(void);
#define glEndTransformFeedback castrel_glEndTransformFeedback
void APIENTRY castrel_glTransformFeedbackVaryings(GLuint program, GLsizei count, const GLchar* const* varyings, GLenum mode);
#define glTransformFeedbackVaryings castrel_glTransformFeedbackVaryings
void APIENTRY castrel_glBindBufferBase(GLenum target, GLuint index, GLuint buffer);
#define glBindBufferBase castrel_glBindBufferBase
void APIENTRY castrel_glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data);
#define glBufferSubData castrel_glBufferSubData
void APIENTRY castrel_glDrawArraysInstanced(GLenum mode, GLint first, GLsizei count, GLsizei instancecount);
#define glDrawArraysInstanced castrel_glDrawArraysInstanced
void* APIENTRY castrel_glMapBufferRange(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access);
#define glMapBufferRange castrel_glMapBufferRange
GLboolean APIENTRY castrel_glUnmapBuffer(GLenum target);
#define glUnmapBuffer castrel_glUnmapBuffer
GLsync APIENTRY castrel_glFenceSync(GLenum condition, GLbitfield flags);
#define glFenceSync castrel_glFenceSync
GLenum APIENTRY castrel_glClientWaitSync(GLsync sync, GLbitfield flags, GLuint64 timeout);
#define glClientWaitSync castrel_glClientWaitSync
void APIENTRY castrel_glDeleteSync(GLsync sync);
#define glDeleteSync castrel_glDeleteSync
void APIENTRY castrel_glVertexAttribIPointer(GLuint index, GLint size, GLenum type, GLsizei stride, const void* pointer);
#define glVertexAttribIPointer castrel_glVertexAttribIPointer
void APIENTRY castrel_glUniform3i(GLint location, GLint v0, GLint v1, GLint v2);
#define glUniform3i castrel_glUniform3i
GLuint APIENTRY castrel_glGetUniformBlockIndex(GLuint program, const GLchar* name);
#define glGetUniformBlockIndex castrel_glGetUniformBlockIndex
void APIENTRY castrel_glUniformBlockBinding(GLuint program, GLuint index, GLuint binding);
#define glUniformBlockBinding castrel_glUniformBlockBinding
void APIENTRY castrel_glGenQueries(GLsizei n, GLuint* ids);
#define glGenQueries castrel_glGenQueries
void APIENTRY castrel_glDeleteQueries(GLsizei n, const GLuint* ids);
#define glDeleteQueries castrel_glDeleteQueries
void APIENTRY castrel_glBeginQuery(GLenum target, GLuint id);
#define glBeginQuery castrel_glBeginQuery
void APIENTRY castrel_glEndQuery(GLenum target);
#define glEndQuery castrel_glEndQuery
void APIENTRY castrel_glGetQueryObjectuiv(GLuint id, GLenum name, GLuint* value);
#define glGetQueryObjectuiv castrel_glGetQueryObjectuiv

void castrelLoadGL();
#endif
