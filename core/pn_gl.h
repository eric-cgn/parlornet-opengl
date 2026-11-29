/* ParlorNet Play: the drawing interface, OpenGL 1.1's core, which Windows XP's opengl32.dll exports and Apple's
 * OpenGL 1.2.1 for Mac OS 9 includes.
 *
 * The core draws only with the calls and names below, which are GL's own. A platform with a real OpenGL defines
 * PN_GL_NATIVE and they are its own. Elsewhere a platform implements each of them (web/ does it over WebGL, with
 * one shader that emulates the fixed function). The rules every backend keeps:
 *  - triangles from client-side vertex arrays of floats: position, normal, texture coordinates, and the current
 *    color (glColor4f);
 *  - the modelview, projection and texture matrices, with their stacks;
 *  - lighting per vertex: the light model's ambient, at most two directional lights (LIGHT0, LIGHT1) with an
 *    infinite viewer, and the material's specular term, all added before texturing, as OpenGL 1.1 does; the
 *    current color is the ambient and diffuse material (COLOR_MATERIAL on AMBIENT_AND_DIFFUSE); normals with
 *    NORMALIZE;
 *  - one texture unit, in MODULATE or DECAL mode; RGBA textures of unsigned bytes whose sides are powers of two no
 *    larger than 1024, with LINEAR filtering, CLAMP, and no mipmaps. The core leaves a one-pixel gutter round
 *    every picture in a texture, a copy of its edge, and keeps its texture coordinates inside it, so CLAMP never
 *    reaches the border color;
 *  - the usual alpha blend (SRC_ALPHA, ONE_MINUS_SRC_ALPHA), a depth test, back-face culling and a scissor box.
 * Nothing newer than 1.1 and no extensions. */
#ifndef PN_GL_H
#define PN_GL_H

#ifdef PN_GL_NATIVE
#include <gl.h>
#else
typedef unsigned int GLenum;
typedef unsigned int GLbitfield;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned char GLboolean;
typedef float GLfloat;
typedef double GLdouble;
typedef void GLvoid;

#define GL_FALSE 0
#define GL_TRUE 1
#define GL_MODELVIEW 0x1700
#define GL_PROJECTION 0x1701
#define GL_TEXTURE 0x1702
#define GL_DEPTH_TEST 0x0B71
#define GL_CULL_FACE 0x0B44
#define GL_BLEND 0x0BE2
#define GL_SCISSOR_TEST 0x0C11
#define GL_LIGHTING 0x0B50
#define GL_LIGHT0 0x4000
#define GL_LIGHT1 0x4001
#define GL_TEXTURE_2D 0x0DE1
#define GL_NORMALIZE 0x0BA1
#define GL_COLOR_MATERIAL 0x0B57
#define GL_VERTEX_ARRAY 0x8074
#define GL_NORMAL_ARRAY 0x8075
#define GL_COLOR_ARRAY 0x8076
#define GL_TEXTURE_COORD_ARRAY 0x8078
#define GL_TRIANGLES 0x0004
#define GL_TRIANGLE_STRIP 0x0005
#define GL_TRIANGLE_FAN 0x0006
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNSIGNED_SHORT 0x1403
#define GL_FLOAT 0x1406
#define GL_AMBIENT 0x1200
#define GL_DIFFUSE 0x1201
#define GL_SPECULAR 0x1202
#define GL_POSITION 0x1203
#define GL_SHININESS 0x1601
#define GL_AMBIENT_AND_DIFFUSE 0x1602
#define GL_FRONT_AND_BACK 0x0408
#define GL_BACK 0x0405
#define GL_LIGHT_MODEL_AMBIENT 0x0B53
#define GL_TEXTURE_ENV 0x2300
#define GL_TEXTURE_ENV_MODE 0x2200
#define GL_MODULATE 0x2100
#define GL_DECAL 0x2101
#define GL_RGBA 0x1908
#define GL_RGBA4 0x8056
#define GL_MAX_TEXTURE_SIZE 0x0D33
#define GL_NO_ERROR 0
#define GL_OUT_OF_MEMORY 0x0505
#define GL_ALPHA 0x1906
#define GL_ALPHA4 0x803B
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_LINEAR 0x2601
#define GL_CLAMP 0x2900
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_LESS 0x0201
#define GL_LEQUAL 0x0203
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_DEPTH_BUFFER_BIT 0x0100

void glMatrixMode(GLenum mode);
void glLoadIdentity(void);
void glLoadMatrixf(const GLfloat *m);
void glMultMatrixf(const GLfloat *m);
void glPushMatrix(void);
void glPopMatrix(void);
void glTranslatef(GLfloat x, GLfloat y, GLfloat z);
void glScalef(GLfloat x, GLfloat y, GLfloat z);
void glRotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z);
void glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f);
void glFrustum(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f);
void glViewport(GLint x, GLint y, GLsizei w, GLsizei h);
void glEnable(GLenum cap);
void glDisable(GLenum cap);
void glEnableClientState(GLenum array);
void glDisableClientState(GLenum array);
void glVertexPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *p);
void glNormalPointer(GLenum type, GLsizei stride, const GLvoid *p);
void glGetIntegerv(GLenum pname, GLint *params);
GLenum glGetError(void);
void glColorPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *p);
void glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const GLvoid *p);
void glDrawArrays(GLenum mode, GLint first, GLsizei count);
void glDrawElements(GLenum mode, GLsizei count, GLenum type, const GLvoid *indices);
void glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
void glNormal3f(GLfloat x, GLfloat y, GLfloat z);
void glLightfv(GLenum light, GLenum pname, const GLfloat *v);
void glLightModelfv(GLenum pname, const GLfloat *v);
void glMaterialfv(GLenum face, GLenum pname, const GLfloat *v);
void glMaterialf(GLenum face, GLenum pname, GLfloat v);
void glColorMaterial(GLenum face, GLenum mode);
void glGenTextures(GLsizei n, GLuint *ids);
void glDeleteTextures(GLsizei n, const GLuint *ids);
void glBindTexture(GLenum target, GLuint id);
void glTexImage2D(GLenum target, GLint level, GLint internal, GLsizei w, GLsizei h, GLint border, GLenum format,
                  GLenum type, const GLvoid *pixels);
void glTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type,
                     const GLvoid *pixels);
void glTexParameteri(GLenum target, GLenum pname, GLint v);
void glTexEnvi(GLenum target, GLenum pname, GLint v);
void glBlendFunc(GLenum s, GLenum d);
void glDepthFunc(GLenum f);
void glDepthMask(GLboolean on);
void glCullFace(GLenum face);
void glScissor(GLint x, GLint y, GLsizei w, GLsizei h);
void glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
void glClear(GLbitfield mask);
void glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a);
void glFlush(void);
#endif

#endif
