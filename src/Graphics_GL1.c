/* Silence deprecation warnings on modern macOS/iOS */
#define GL_SILENCE_DEPRECATION
#define GLES_SILENCE_DEPRECATION
#define CC_SCRATCH_VBS_ARE_DYNAMIC

#include "Core.h"
#if CC_GFX_BACKEND == CC_GFX_BACKEND_GL1
#include "_GraphicsBase.h"
#include "Errors.h"
#include "Window.h"
#include "Options.h"

#if defined CC_BUILD_WIN
	#define CC_BUILD_GL11_FALLBACK
#endif

/* The OpenGL backend is a bit of a mess, since it's really 2 backends in one:
 * - OpenGL 1.5 or OpenGL 1.2 + GL_ARB_vertex_buffer_object (default desktop backend)
 * - OpenGL 1.1 (completely lacking GPU, fallbacks to say Windows built-in software rasteriser)

  NOTE: Make sure when changing this or Graphics_GL11.c, to keep things in sync
*/
#include "../misc/opengl/GLCommon.h"

/* e.g. GLAPI void APIENTRY glFunction(int value); */
#define GL_FUNC(retType, name, args) GLAPI retType APIENTRY name args;
#include "../misc/opengl/GL1Funcs.h"
#if defined CC_BUILD_SYMBIAN
#include "../misc/opengl/GL2Funcs.h"

static cc_bool mbx;
#endif

#if CC_BUILD_MAXSTACK <= (64 * 1024)
static cc_uint16 gl_indices[GFX_MAX_INDICES];
#define GL_INDICES
#endif

/* OpenGL functions use stdcall instead of cdecl on Windows */
static void (APIENTRY *_glBindBuffer)(GLenum target, GfxResourceID buffer); /* NOTE: buffer is actually a GLuint in OpenGL */
static void (APIENTRY *_glDeleteBuffers)(GLsizei n, const GLuint *buffers);
static void (APIENTRY *_glGenBuffers)(GLsizei n, GLuint *buffers);
static void (APIENTRY *_glBufferData)(GLenum target, cc_uintptr size, const GLvoid* data, GLenum usage);
static void (APIENTRY *_glBufferSubData)(GLenum target, cc_uintptr offset, cc_uintptr size, const GLvoid* data);


#if defined CC_BUILD_GL11_FALLBACK
/* Note the following about calling OpenGL functions on Windows */
/*  1) wglGetProcAddress returns a context specific address */
/*  2) dllimport functions are implemented using indirect function pointers */
/*     https://web.archive.org/web/20080321171626/http://blogs.msdn.com/oldnewthing/archive/2006/07/20/672695.aspx */
/*     https://web.archive.org/web/20071016185327/http://blogs.msdn.com/oldnewthing/archive/2006/07/27/680250.aspx */
/* Therefore one layer of indirection can be avoided by calling wglGetProcAddress functions instead */
/*  e.g. if _glDrawElements = wglGetProcAddress("glDrawElements") */
/*    call [glDrawElements]  --> opengl32.dll thunk--> GL driver thunk --> GL driver implementation */
/*    call [_glDrawElements] --> GL driver thunk --> GL driver implementation */

/* e.g. typedef void (APIENTRY *FP_glFunction)(int value); */
#undef  GL_FUNC
#define GL_FUNC(retType, name, args) typedef retType (APIENTRY *FP_ ## name)args;
#include "../misc/opengl/GL1Funcs.h"

/* e.g. static void (APIENTRY *_glFunction)(int value); */
#undef  GL_FUNC
#define GL_FUNC(retType, name, args) static retType (APIENTRY *_ ## name)args;
#include "../misc/opengl/GL1Funcs.h"

static const struct DynamicLibSym coreFuncs[] = {
	/* e.g. { DYNAMICLIB_QUOTE(name), (void**)&_ ## name }, */
	#undef  GL_FUNC
	#define GL_FUNC(retType, name, args) { DYNAMICLIB_QUOTE(name), (void**)&_ ## name },
	#include "../misc/opengl/GL1Funcs.h"
};
#else
	#include "../misc/opengl/GL1Macros.h"
#endif

typedef void (*GL_SetupVBFunc)(void);
typedef void (*GL_SetupVBRangeFunc)(int startVertex);
static GL_SetupVBFunc gfx_setupVBFunc;
static GL_SetupVBRangeFunc gfx_setupVBRangeFunc;

#include "_GLShared.h"
static void GLBackend_Init(void);

void Gfx_Create(void) {
	GLContext_Create();
#ifdef CC_BUILD_GL11_FALLBACK
	GLContext_GetAll(coreFuncs, Array_Elems(coreFuncs));
#endif
#ifndef CC_BUILD_GLES
	customMipmapsLevels = true;
#endif
	Gfx.BackendType     = CC_GFX_BACKEND_GL1;

	GL_InitCommon();
	GLBackend_Init();
	Gfx_RestoreState();
	GLContext_SetVSync(gfx_vsync);
}


/*########################################################################################################################*
*------------------------------------------------Buffer generation/deletion-----------------------------------------------*
*#########################################################################################################################*/
/* Necessary to implement this way, so works on both little endian and big endian systems */
typedef GfxResourceID (*GenGLBuffer)(void);
typedef void (*DelGLBuffer)(GfxResourceID id);

static GfxResourceID defaultGenBuffer(void) {
	GLuint buf = 0;
	_glGenBuffers(1, &buf);
	return uint_to_ptr(buf);
}

static void defaultDelBuffer(GfxResourceID id) {
	GLuint buf = ptr_to_uint(id);
	_glDeleteBuffers(1, &buf);
}

static GenGLBuffer genBuffer = defaultGenBuffer;
static DelGLBuffer delBuffer = defaultDelBuffer;


/*########################################################################################################################*
*-------------------------------------------------------Index buffers-----------------------------------------------------*
*#########################################################################################################################*/
GfxResourceID Gfx_CreateIb2(int count, Gfx_FillIBFunc fillFunc, void* obj) {
#ifndef GL_INDICES
	cc_uint16 gl_indices[GFX_MAX_INDICES];
#endif
	GfxResourceID id = genBuffer();
	cc_uint32 size   = count * sizeof(cc_uint16);

	fillFunc(gl_indices, count, obj);
	_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, id);
	_glBufferData(GL_ELEMENT_ARRAY_BUFFER, size, gl_indices, GL_STATIC_DRAW);
	return id;
}

void Gfx_BindIb(GfxResourceID ib) { _glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib); }

void Gfx_DeleteIb(GfxResourceID* ib) {
	GfxResourceID id = *ib;
	if (!id) return;

	delBuffer(id);
	*ib = 0;
}


/*########################################################################################################################*
*------------------------------------------------------Vertex buffers-----------------------------------------------------*
*#########################################################################################################################*/
static GfxResourceID Gfx_AllocStaticVb(VertexFormat fmt, int count) {
	GfxResourceID id = genBuffer();
	_glBindBuffer(GL_ARRAY_BUFFER, id);
	return id;
}

void Gfx_BindVb(GfxResourceID vb) { 
	_glBindBuffer(GL_ARRAY_BUFFER, vb); 
}

void Gfx_DeleteVb(GfxResourceID* vb) {
	GfxResourceID id = *vb;
	if (id) delBuffer(id);
	*vb = 0;
}

void* Gfx_LockVb(GfxResourceID vb, VertexFormat fmt, int count) {
	return FastAllocTempMem(count * strideSizes[fmt]);
}

static cc_bool UnlockVb(GfxResourceID vb) {
	_glBufferData(GL_ARRAY_BUFFER, tmpSize, tmpData, GL_STATIC_DRAW);
#if defined CC_BUILD_SYMBIAN
	return _glGetError() != GL_OUT_OF_MEMORY;
#else
	return true;
#endif
}


/*########################################################################################################################*
*--------------------------------------------------Dynamic vertex buffers-------------------------------------------------*
*#########################################################################################################################*/
static GfxResourceID Gfx_AllocDynamicVb(VertexFormat fmt, int maxVertices) {
	GfxResourceID id = genBuffer();
	cc_uint32 size   = maxVertices * strideSizes[fmt];

	_glBindBuffer(GL_ARRAY_BUFFER, id);
	_glBufferData(GL_ARRAY_BUFFER, size, NULL, GL_DYNAMIC_DRAW);
	return id;
}

void Gfx_BindDynamicVb(GfxResourceID vb) {
	_glBindBuffer(GL_ARRAY_BUFFER, vb); 
}

void Gfx_DeleteDynamicVb(GfxResourceID* vb) {
	GfxResourceID id = *vb;
	if (id) delBuffer(id);
	*vb = 0;
}

void* Gfx_LockDynamicVb(GfxResourceID vb, VertexFormat fmt, int count) {
	return FastAllocTempMem(count * strideSizes[fmt]);
}

void Gfx_UnlockDynamicVb(GfxResourceID vb) {
	_glBindBuffer(GL_ARRAY_BUFFER, vb);
	_glBufferSubData(GL_ARRAY_BUFFER, 0, tmpSize, tmpData);
}


/*########################################################################################################################*
*--------------------------------------------------Scratch Vertex buffers-------------------------------------------------*
*#########################################################################################################################*/
void Gfx_SetScratchVbData(GfxResourceID vb, void* vertices, int vCount) {
	cc_uint32 size = vCount * gfx_stride;
	_glBindBuffer(GL_ARRAY_BUFFER, vb);
	_glBufferSubData(GL_ARRAY_BUFFER, 0, size, vertices);
}


/*########################################################################################################################*
*----------------------------------------------------------Drawing--------------------------------------------------------*
*#########################################################################################################################*/
/* no client side array, use vertex buffer object */
#define VB_PTR 0
#define IB_PTR NULL

static void GL_SetupVbColoured(void) {
	_glVertexPointer(3, GL_FLOAT,        SIZEOF_VERTEX_COLOURED, (GLpointer)(VB_PTR +  0));
	_glColorPointer(4, GL_UNSIGNED_BYTE, SIZEOF_VERTEX_COLOURED, (GLpointer)(VB_PTR + 12));
}

static void GL_SetupVbTextured(void) {
	_glVertexPointer(3, GL_FLOAT,        SIZEOF_VERTEX_TEXTURED, (GLpointer)(VB_PTR +  0));
	_glColorPointer(4, GL_UNSIGNED_BYTE, SIZEOF_VERTEX_TEXTURED, (GLpointer)(VB_PTR + 12));
	_glTexCoordPointer(2, GL_FLOAT,      SIZEOF_VERTEX_TEXTURED, (GLpointer)(VB_PTR + 16));
}

static void GL_SetupVbColoured_Range(int startVertex) {
	cc_uint32 offset = startVertex * SIZEOF_VERTEX_COLOURED;
	_glVertexPointer(3, GL_FLOAT,          SIZEOF_VERTEX_COLOURED, (GLpointer)(VB_PTR + offset +  0));
	_glColorPointer(4, GL_UNSIGNED_BYTE,   SIZEOF_VERTEX_COLOURED, (GLpointer)(VB_PTR + offset + 12));
}

static void GL_SetupVbTextured_Range(int startVertex) {
	cc_uint32 offset = startVertex * SIZEOF_VERTEX_TEXTURED;
	_glVertexPointer(3,  GL_FLOAT,         SIZEOF_VERTEX_TEXTURED, (GLpointer)(VB_PTR + offset +  0));
	_glColorPointer(4, GL_UNSIGNED_BYTE,   SIZEOF_VERTEX_TEXTURED, (GLpointer)(VB_PTR + offset + 12));
	_glTexCoordPointer(2, GL_FLOAT,        SIZEOF_VERTEX_TEXTURED, (GLpointer)(VB_PTR + offset + 16));
}

static void SetVertexFormat(VertexFormat fmt) {
	if (fmt == VERTEX_FORMAT_TEXTURED) {
		_glEnableClientState(GL_TEXTURE_COORD_ARRAY);
		_glEnable(GL_TEXTURE_2D);

		gfx_setupVBFunc      = GL_SetupVbTextured;
		gfx_setupVBRangeFunc = GL_SetupVbTextured_Range;
	} else {
		_glDisableClientState(GL_TEXTURE_COORD_ARRAY);
		_glDisable(GL_TEXTURE_2D);

		gfx_setupVBFunc      = GL_SetupVbColoured;
		gfx_setupVBRangeFunc = GL_SetupVbColoured_Range;
	}
}

void Gfx_DrawVb_Lines(int verticesCount) {
	gfx_setupVBFunc();
	_glDrawArrays(GL_LINES, 0, verticesCount);
}

void Gfx_DrawVb_IndexedTris_Range(int verticesCount, int startVertex, DrawHints hints) {
	gfx_setupVBRangeFunc(startVertex);
	_glDrawElements(GL_TRIANGLES, ICOUNT(verticesCount), GL_UNSIGNED_SHORT, IB_PTR);
}

void Gfx_DrawVb_IndexedTris(int verticesCount) {
	gfx_setupVBFunc();
	_glDrawElements(GL_TRIANGLES, ICOUNT(verticesCount), GL_UNSIGNED_SHORT, IB_PTR);
}

void Gfx_DrawIndexedTris_T2fC4b(int verticesCount, int startVertex, DrawHints hints) {
	cc_uint32 offset = startVertex * SIZEOF_VERTEX_TEXTURED;
	_glVertexPointer(3, GL_FLOAT,        SIZEOF_VERTEX_TEXTURED, (GLpointer)(VB_PTR + offset +  0));
	_glColorPointer(4, GL_UNSIGNED_BYTE, SIZEOF_VERTEX_TEXTURED, (GLpointer)(VB_PTR + offset + 12));
	_glTexCoordPointer(2, GL_FLOAT,      SIZEOF_VERTEX_TEXTURED, (GLpointer)(VB_PTR + offset + 16));
	_glDrawElements(GL_TRIANGLES,        ICOUNT(verticesCount),  GL_UNSIGNED_SHORT, IB_PTR);
}


/*########################################################################################################################*
*---------------------------------------------------------Textures--------------------------------------------------------*
*#########################################################################################################################*/
void Gfx_BindTexture(GfxResourceID texID) { setTexture(texID); }


/*########################################################################################################################*
*-----------------------------------------------------State management----------------------------------------------------*
*#########################################################################################################################*/
void Gfx_SetFog(cc_bool enabled) {
	gfx_fogEnabled = enabled;
	if (enabled) { _glEnable(GL_FOG); } else { _glDisable(GL_FOG); }
}

static void SetFogColor(PackedCol color) {
	float rgba[4];
	rgba[0] = PackedCol_R(color) / 255.0f; 
	rgba[1] = PackedCol_G(color) / 255.0f;
	rgba[2] = PackedCol_B(color) / 255.0f; 
	rgba[3] = PackedCol_A(color) / 255.0f;

	_glFogfv(GL_FOG_COLOR, rgba);
}

static void SetFogDensity(float value) {
	_glFogf(GL_FOG_DENSITY, value);
}

static void SetFogEnd(float value) {
	_glFogf(GL_FOG_END, value);
}

static void SetFogMode(FogFunc func) {
	static GLint modes[3] = { GL_LINEAR, GL_EXP, GL_EXP2 };

#ifdef CC_BUILD_GLES
	/* OpenGL ES doesn't support glFogi, so use glFogf instead */
	/*  https://www.khronos.org/registry/OpenGL-Refpages/es1.1/xhtml/ */
	_glFogf(GL_FOG_MODE, modes[func]);
#else
	_glFogi(GL_FOG_MODE, modes[func]);
#endif
}

static void SetAlphaTest(cc_bool enabled) {
	if (enabled) { _glEnable(GL_ALPHA_TEST); } else { _glDisable(GL_ALPHA_TEST); }
}

void Gfx_DepthOnlyRendering(cc_bool depthOnly) {
#ifdef CC_BUILD_SYMBIAN
	if (mbx) {
		/* On PowerVR MBX cards, glColorMask appears to be unimplemented in hardware */
		/*  and thus any usage of it significantly hurts performance. */
		/* So instead, draw with blending of 'new_RGB = current_RGB' - that way */
		/*  depth buffer is updated while the colour buffer remain unchanged. */
		if (depthOnly) {
			_glBlendFunc(GL_ZERO, GL_ONE);
			Gfx_SetAlphaBlending(true);
		} else {
			_glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		}
		return;
	}
#endif
    DefaultDepthOnlyRendering(depthOnly);
	
	if (depthOnly) { _glDisable(GL_TEXTURE_2D); } else { _glEnable(GL_TEXTURE_2D); }
}


/*########################################################################################################################*
*---------------------------------------------------------Matrices--------------------------------------------------------*
*#########################################################################################################################*/
static GLenum matrix_modes[] = { GL_PROJECTION, GL_MODELVIEW, GL_TEXTURE };
static int lastMatrix;

void Gfx_LoadMatrix(MatrixType type, const struct Matrix* matrix) {
	if (type != lastMatrix) { lastMatrix = type; _glMatrixMode(matrix_modes[type]); }

	if (matrix == &Matrix_Identity) {
		_glLoadIdentity();
	} else {
		_glLoadMatrixf((const float*)matrix);
	}
}

void Gfx_LoadMVP(const struct Matrix* view, const struct Matrix* proj, struct Matrix* mvp) {
	Gfx_LoadMatrix(MATRIX_VIEW, view);
	Gfx_LoadMatrix(MATRIX_PROJ, proj);
	Matrix_Mul(mvp, view, proj);
}

static struct Matrix texMatrix = Matrix_IdentityValue;
void Gfx_EnableTextureOffset(float x, float y) {
	texMatrix.row4.x = x; texMatrix.row4.y = y;
	Gfx_LoadMatrix(2, &texMatrix);
}

void Gfx_DisableTextureOffset(void) { Gfx_LoadMatrix(2, &Matrix_Identity); }


/*########################################################################################################################*
*-------------------------------------------------------State setup-------------------------------------------------------*
*#########################################################################################################################*/
/*########################################################################################################################*
*---------------------------------------------------Shaders (postprocesado)-----------------------------------------------*
*#########################################################################################################################*/
/* Efecto de pantalla completa: despues de dibujar el mundo, se copia la imagen a una textura y se */
/* vuelve a dibujar con brillo suave y vineta. Hay dos modos:                                       */
/*  - Modo shader (GLSL): ademas mejora el color y la nitidez. Solo en GPUs con un compilador GLSL   */
/*    confiable (algunos drivers viejos, como Intel GMA, se cierran al compilar shaders).            */
/*  - Modo compatible: usa solo funciones basicas de OpenGL (mezcla de colores), sin GLSL.           */
/* Si el juego llega a cerrarse mientras compila el shader, la proxima vez se usa el modo compatible. */
cc_bool Gfx_ShadersEnabled;

#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER   0x8B31
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS  0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS     0x8B82
#endif
#ifndef GL_TEXTURE_MAG_FILTER
#define GL_TEXTURE_MAG_FILTER 0x2800
#endif
#ifndef GL_TEXTURE_WRAP_S
#define GL_TEXTURE_WRAP_S  0x2802
#endif
#ifndef GL_TEXTURE_WRAP_T
#define GL_TEXTURE_WRAP_T  0x2803
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE   0x812F
#endif
#ifndef GL_ZERO
#define GL_ZERO            0x0000
#endif
#ifndef GL_ONE
#define GL_ONE             0x0001
#endif
#ifndef GL_DST_COLOR
#define GL_DST_COLOR       0x0306
#endif
#ifndef GL_TRIANGLE_FAN
#define GL_TRIANGLE_FAN    0x0006
#endif

/* Opcion que se guarda mientras se compila el shader. Si el juego se cierra en ese momento, */
/* queda guardada y la proxima vez ya no se intenta usar GLSL en esta GPU. */
#define POST_GUARD_KEY "gfx-shaders-testing"

static GLuint (APIENTRY *_pCreateShader)(GLenum type);
static void   (APIENTRY *_pShaderSource)(GLuint shader, GLsizei count, const char** string, const GLint* length);
static void   (APIENTRY *_pCompileShader)(GLuint shader);
static void   (APIENTRY *_pGetShaderiv)(GLuint shader, GLenum pname, GLint* params);
static void   (APIENTRY *_pDeleteShader)(GLuint shader);
static GLuint (APIENTRY *_pCreateProgram)(void);
static void   (APIENTRY *_pAttachShader)(GLuint program, GLuint shader);
static void   (APIENTRY *_pLinkProgram)(GLuint program);
static void   (APIENTRY *_pGetProgramiv)(GLuint program, GLenum pname, GLint* params);
static void   (APIENTRY *_pUseProgram)(GLuint program);
static void   (APIENTRY *_pDeleteProgram)(GLuint program);
static GLint  (APIENTRY *_pGetUniformLocation)(GLuint program, const char* name);
static void   (APIENTRY *_pUniform1i)(GLint location, GLint v0);
static void   (APIENTRY *_pUniform2f)(GLint location, float v0, float v1);
static void   (APIENTRY *_pCopyTexSubImage2D)(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint x, GLint y, GLsizei width, GLsizei height);

static struct PostShader {
	cc_bool tried, ready, glsl;
	GLuint prog, tex;
	GLint locTex, locTexel, locExtent;
	int texW, texH; /* tamano de la textura (potencia de 2) */
} post;

static const char* post_vertex =
	"varying vec2 uv;\n"
	"void main() {\n"
	"	gl_Position = gl_Vertex;\n"
	"	uv = gl_MultiTexCoord0.xy;\n"
	"}\n";

static const char* post_fragment =
	"uniform sampler2D tex;\n"
	"uniform vec2 texel;\n"
	"uniform vec2 extent;\n"
	"varying vec2 uv;\n"
	"void main() {\n"
	"	vec2 hi = extent - texel * 0.5;\n"
	"	vec3 c  = texture2D(tex, uv).rgb;\n"
	/* nitidez suave: se compara con el promedio de los vecinos */
	"	vec2 o  = texel * 1.5;\n"
	"	vec3 b  = texture2D(tex, min(uv + vec2( o.x, 0.0), hi)).rgb;\n"
	"	b += texture2D(tex, min(uv - vec2( o.x, 0.0), hi)).rgb;\n"
	"	b += texture2D(tex, min(uv + vec2(0.0,  o.y), hi)).rgb;\n"
	"	b += texture2D(tex, min(uv - vec2(0.0,  o.y), hi)).rgb;\n"
	"	vec3 col = c + (c - b * 0.25) * 0.30;\n"
	/* brillo suave: las zonas muy claras de alrededor se difuminan sobre la imagen */
	"	vec2 g  = texel * 4.0;\n"
	"	vec3 glow = texture2D(tex, min(uv + g, hi)).rgb;\n"
	"	glow += texture2D(tex, min(uv - g, hi)).rgb;\n"
	"	glow += texture2D(tex, min(uv + vec2( g.x, -g.y), hi)).rgb;\n"
	"	glow += texture2D(tex, min(uv + vec2(-g.x,  g.y), hi)).rgb;\n"
	"	glow *= 0.25;\n"
	"	float bright = max(dot(glow, vec3(0.299, 0.587, 0.114)) - 0.65, 0.0);\n"
	"	col += glow * bright * 0.9;\n"
	/* color: un poco mas de saturacion y contraste, tono calido */
	"	float luma = dot(col, vec3(0.299, 0.587, 0.114));\n"
	"	col = mix(vec3(luma), col, 1.18);\n"
	"	col = (col - 0.5) * 1.06 + 0.5;\n"
	"	col *= vec3(1.03, 1.0, 0.96);\n"
	/* vineta suave en las esquinas */
	"	vec2 p = uv / extent - 0.5;\n"
	"	col *= 1.0 - dot(p, p) * 0.45;\n"
	"	gl_FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);\n"
	"}\n";

#define POST_FUNC(var, name) { void* addr = GLContext_GetAddress(name); if (!addr) return false; *(void**)&(var) = addr; }

static cc_bool Post_Contains(const char* str, const char* part) {
	int i, j;
	char c;
	if (!str) return false;

	for (i = 0; str[i]; i++)
	{
		for (j = 0; part[j]; j++)
		{
			c = str[i + j];
			if (!c) return false;
			if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
			if (c != part[j]) break;
		}
		if (!part[j]) return true;
	}
	return false;
}

/* Algunos drivers de Intel viejos (GMA, "Express Chipset") se cierran al compilar shaders */
static cc_bool Post_GlslAllowed(void) {
	const char* vendor   = (const char*)_glGetString(GL_VENDOR);
	const char* renderer = (const char*)_glGetString(GL_RENDERER);

	if (Options_GetBool(POST_GUARD_KEY, false)) return false;
	if (Post_Contains(renderer, "software") || Post_Contains(renderer, "generic")) return false;

	if (Post_Contains(vendor, "intel") || Post_Contains(renderer, "intel")) {
		if (Post_Contains(renderer, "express") || Post_Contains(renderer, "chipset")) return false;
		if (Post_Contains(renderer, "gma")     || Post_Contains(renderer, "4 series")) return false;
		if (Post_Contains(renderer, "945")     || Post_Contains(renderer, "965")) return false;
		if (Post_Contains(renderer, "g33")     || Post_Contains(renderer, "g41")) return false;
		if (Post_Contains(renderer, "g45")     || Post_Contains(renderer, "q45")) return false;
		if (Post_Contains(renderer, "q35")     || Post_Contains(renderer, "x3100")) return false;
	}
	return true;
}

static cc_bool Post_LoadGlslFunctions(void) {
	POST_FUNC(_pCreateShader,       "glCreateShader");
	POST_FUNC(_pShaderSource,       "glShaderSource");
	POST_FUNC(_pCompileShader,      "glCompileShader");
	POST_FUNC(_pGetShaderiv,        "glGetShaderiv");
	POST_FUNC(_pDeleteShader,       "glDeleteShader");
	POST_FUNC(_pCreateProgram,      "glCreateProgram");
	POST_FUNC(_pAttachShader,       "glAttachShader");
	POST_FUNC(_pLinkProgram,        "glLinkProgram");
	POST_FUNC(_pGetProgramiv,       "glGetProgramiv");
	POST_FUNC(_pUseProgram,         "glUseProgram");
	POST_FUNC(_pDeleteProgram,      "glDeleteProgram");
	POST_FUNC(_pGetUniformLocation, "glGetUniformLocation");
	POST_FUNC(_pUniform1i,          "glUniform1i");
	POST_FUNC(_pUniform2f,          "glUniform2f");
	return true;
}

static GLuint Post_Compile(GLenum type, const char* source) {
	GLuint shader = _pCreateShader(type);
	GLint status  = 0;
	if (!shader) return 0;

	_pShaderSource(shader, 1, &source, NULL);
	_pCompileShader(shader);
	_pGetShaderiv(shader, GL_COMPILE_STATUS, &status);

	if (!status) { _pDeleteShader(shader); return 0; }
	return shader;
}

/* Intenta preparar el shader GLSL. Si algo falla, se usa el modo compatible */
static void Post_SetupGlsl(void) {
	GLuint vs, fs;
	GLint status = 0;

	if (!Post_GlslAllowed()) return;
	if (!Post_LoadGlslFunctions()) return;

	/* si el juego se cierra durante la compilacion, esta marca queda guardada */
	Options_SetBool(POST_GUARD_KEY, true);
	Options_SaveIfChanged();

	vs = Post_Compile(GL_VERTEX_SHADER,   post_vertex);
	fs = Post_Compile(GL_FRAGMENT_SHADER, post_fragment);
	if (vs && fs) {
		post.prog = _pCreateProgram();
		_pAttachShader(post.prog, vs);
		_pAttachShader(post.prog, fs);
		_pLinkProgram(post.prog);
		_pGetProgramiv(post.prog, GL_LINK_STATUS, &status);

		if (status) {
			post.locTex    = _pGetUniformLocation(post.prog, "tex");
			post.locTexel  = _pGetUniformLocation(post.prog, "texel");
			post.locExtent = _pGetUniformLocation(post.prog, "extent");
			post.glsl      = true;
		} else {
			_pDeleteProgram(post.prog);
			post.prog = 0;
		}
	}
	if (vs) _pDeleteShader(vs);
	if (fs) _pDeleteShader(fs);

	Options_SetBool(POST_GUARD_KEY, false);
	Options_SaveIfChanged();
}

static cc_bool Post_Setup(void) {
	post.tried = true;
	post.ready = false;
	post.glsl  = false;

	/* la copia de la imagen a una textura es del OpenGL 1.1 basico */
	POST_FUNC(_pCopyTexSubImage2D, "glCopyTexSubImage2D");
	_glGenTextures(1, &post.tex);
	post.texW = 0;
	post.texH = 0;

	Post_SetupGlsl();
	post.ready = true;
	return true;
}

/* Cuando se pierde el contexto de OpenGL, los objetos ya no existen */
static void Post_Reset(void) {
	post.tried = false;
	post.ready = false;
	post.glsl  = false;
	post.prog  = 0;
	post.tex   = 0;
	post.texW  = 0;
	post.texH  = 0;
}

cc_bool Gfx_ShadersSupported(void) {
	if (!post.tried) Post_Setup();
	return post.ready;
}

static int Post_Pow2(int value) {
	int p = 1;
	while (p < value) p <<= 1;
	return p;
}

/* Dibuja la imagen copiada, desplazada (dx, dy) pixeles. Solo se dibuja la parte donde hay imagen valida */
static void Post_DrawTap(int w, int h, int tw, int th, int dx, int dy) {
	int sx0 = max(0, dx), sx1 = min(w, w + dx);
	int sy0 = max(0, dy), sy1 = min(h, h + dy);
	float x0 = (sx0 - dx) * 2.0f / w - 1.0f, x1 = (sx1 - dx) * 2.0f / w - 1.0f;
	float y0 = (sy0 - dy) * 2.0f / h - 1.0f, y1 = (sy1 - dy) * 2.0f / h - 1.0f;
	float u0 = sx0 / (float)tw, u1 = sx1 / (float)tw;
	float v0 = sy0 / (float)th, v1 = sy1 / (float)th;

	_glBegin(GL_QUADS);
	_glTexCoord2f(u0, v0); _glVertex3f(x0, y0, 0.0f);
	_glTexCoord2f(u1, v0); _glVertex3f(x1, y0, 0.0f);
	_glTexCoord2f(u1, v1); _glVertex3f(x1, y1, 0.0f);
	_glTexCoord2f(u0, v1); _glVertex3f(x0, y1, 0.0f);
	_glEnd();
}

/* Modo compatible: brillo suave y vineta usando solo mezcla de colores */
static void Post_ApplyBasic(int w, int h, int tw, int th) {
	static const int taps[4][2] = { {  3, 0 }, { -3, 0 }, { 0,  3 }, { 0, -3 } };
	int i;
	float angle;

	/* brillo suave: se suma la imagen (un poco desplazada) multiplicada por la que ya hay, */
	/*  asi las zonas claras brillan mas que las oscuras */
	Gfx_SetAlphaBlending(true);
	_glBlendFunc(GL_DST_COLOR, GL_ONE);
	_glColor4ub(26, 24, 20, 255);
	for (i = 0; i < 4; i++)
	{
		Post_DrawTap(w, h, tw, th, taps[i][0], taps[i][1]);
	}

	/* vineta: se oscurecen las esquinas con un degradado circular */
	_glDisable(GL_TEXTURE_2D);
	_glBlendFunc(GL_DST_COLOR, GL_ZERO);
	_glBegin(GL_TRIANGLE_FAN);
	_glColor4ub(255, 255, 255, 255);
	_glVertex3f(0.0f, 0.0f, 0.0f);
	for (i = 0; i <= 24; i++)
	{
		angle = i * (2.0f * MATH_PI / 24.0f);
		_glColor4ub(190, 190, 190, 255);
		_glVertex3f(Math_CosF(angle) * 1.5f, Math_SinF(angle) * 1.5f, 0.0f);
	}
	_glEnd();

	_glEnable(GL_TEXTURE_2D);
	_glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	_glColor4ub(255, 255, 255, 255);
}

/* Modo shader: todo el efecto en una sola pasada */
static void Post_ApplyGlsl(int w, int h, int tw, int th) {
	float u = w / (float)tw;
	float v = h / (float)th;

	_pUseProgram(post.prog);
	_pUniform1i(post.locTex, 0);
	_pUniform2f(post.locTexel,  1.0f / tw, 1.0f / th);
	_pUniform2f(post.locExtent, u, v);

	_glBegin(GL_QUADS);
	_glTexCoord2f(0.0f, 0.0f); _glVertex3f(-1.0f, -1.0f, 0.0f);
	_glTexCoord2f(u,    0.0f); _glVertex3f( 1.0f, -1.0f, 0.0f);
	_glTexCoord2f(u,    v);    _glVertex3f( 1.0f,  1.0f, 0.0f);
	_glTexCoord2f(0.0f, v);    _glVertex3f(-1.0f,  1.0f, 0.0f);
	_glEnd();
	_pUseProgram(0);
}

void Gfx_ShadersApply(void) {
	int w = Window_Main.Width, h = Window_Main.Height;
	int tw, th;
	cc_bool fog, blend, atest, dtest, dwrite;

	if (!Gfx_ShadersEnabled || Gfx.LostContext || w <= 0 || h <= 0) return;
	if (!Gfx_ShadersSupported()) { Gfx_ShadersEnabled = false; return; }

	tw = Post_Pow2(w);
	th = Post_Pow2(h);
	if (!Gfx_CheckTextureSize(tw, th, 0)) { Gfx_ShadersEnabled = false; return; }

	_glEnable(GL_TEXTURE_2D);
	_glBindTexture(GL_TEXTURE_2D, post.tex);
	if (tw != post.texW || th != post.texH) {
		_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw, th, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		post.texW = tw;
		post.texH = th;
	}

	/* la imagen ya dibujada se copia a la textura */
	_pCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);

	fog    = Gfx_GetFog();
	blend  = gfx_alphaBlend;
	atest  = gfx_alphaTest;
	dtest  = gfx_depthTest;
	dwrite = gfx_depthWrite;

	Gfx_SetFog(false);
	Gfx_SetAlphaBlending(false);
	Gfx_SetAlphaTest(false);
	Gfx_SetDepthTest(false);
	Gfx_SetDepthWrite(false);
	Gfx_LoadMatrix(MATRIX_PROJ, &Matrix_Identity);
	Gfx_LoadMatrix(MATRIX_VIEW, &Matrix_Identity);

	if (post.glsl) {
		Post_ApplyGlsl(w, h, tw, th);
	} else {
		Post_ApplyBasic(w, h, tw, th);
	}

	Gfx_SetFog(fog);
	Gfx_SetAlphaBlending(blend);
	Gfx_SetAlphaTest(atest);
	Gfx_SetDepthTest(dtest);
	Gfx_SetDepthWrite(dwrite);
}


static void Gfx_FreeState(void) {
	Post_Reset();
	FreeDefaultResources();
}
static void Gfx_RestoreState(void) {
	InitDefaultResources();
	_glEnableClientState(GL_VERTEX_ARRAY);
	_glEnableClientState(GL_COLOR_ARRAY);

	gfx_format = -1;
	lastMatrix = -1;

	gfx_clearColor = 0;
	gfx_fogColor   = 0;
	gfx_fogEnd     = -1.0f;
	gfx_fogDensity = -1.0f;
	gfx_fogMode    = -1;

	_glHint(GL_FOG_HINT, GL_NICEST);
	_glDisable(0x0BD0); /* GL_DITHER, no hace falta con colores de 32 bits */
#if defined CC_BUILD_SYMBIAN
	_glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_NICEST);
#endif

	_glAlphaFunc(GL_GREATER, 0.5f);
	_glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	_glDepthFunc(GL_LEQUAL);
}

cc_bool Gfx_WarnIfNecessary(void) {
	cc_string renderer = String_FromReadonly((const char*)_glGetString(GL_RENDERER));

	if (String_ContainsConst(&renderer, "llvmpipe")) {
		Chat_AddRaw("&cSe usa render por software, el rendimiento sera muy malo.");
		Chat_AddRaw("&cPuede que VSync no funcione y desaparezcan nubes y bordes.");
		Chat_AddRaw("&cPuede que necesites instalar drivers de video.");

		Gfx.Limitations |= GFX_LIMIT_VERTEX_ONLY_FOG;
		return true;
	}
	if (String_ContainsConst(&renderer, "Intel")) {
		Chat_AddRaw("&cLas tarjetas Intel tienen problemas con la version OpenGL.");
		Chat_AddRaw("&cPuede que VSync no funcione y desaparezcan nubes y bordes.");
		#ifdef CC_BUILD_WIN
		Chat_AddRaw("&cPrueba la version Direct3D 9.");
		#endif

		Gfx.Limitations |= GFX_LIMIT_VERTEX_ONLY_FOG;
		return true;
	}
#if defined CC_BUILD_SYMBIAN
	if (String_ContainsConst(&renderer, "SGX")) {
	} else if (String_ContainsConst(&renderer, "MBX")) {
		Gfx.Limitations |= GFX_LIMIT_MINIMAL;
		mbx = true;
	} else if (!String_ContainsConst(&renderer, "HW")) {
		Chat_AddRaw("&cSe usa render por software, el rendimiento sera muy malo.");

		Gfx.Limitations |= GFX_LIMIT_MINIMAL;
		return true;
	}
#endif
	return false;
}

cc_bool Gfx_GetUIOptions(struct MenuOptionsScreen* s) { return false; }

void Gfx_GetApiInfo(cc_string* info) {
	int pointerSize = sizeof(void*) * 8;

	String_Format1(info, "-- Using OpenGL (%i bit) --\n", &pointerSize);
	GetGLApiInfo(info);
}


/*########################################################################################################################*
*-------------------------------------------------------Compatibility-----------------------------------------------------*
*#########################################################################################################################*/
#ifdef CC_BUILD_GL11_FALLBACK
static FP_glDrawElements    _realDrawElements;
static FP_glColorPointer    _realColorPointer;
static FP_glTexCoordPointer _realTexCoordPointer;
static FP_glVertexPointer   _realVertexPointer;

/* On Windows, can replace the GL function drawing with these 1.1 fallbacks */
/* fake vertex buffer objects by using client side pointers instead */
typedef struct legacy_buffer { cc_uint8* data; } legacy_buffer;
static legacy_buffer* cur_ib;
static legacy_buffer* cur_vb;
#define legacy_GetBuffer(target) (target == GL_ELEMENT_ARRAY_BUFFER ? &cur_ib : &cur_vb);

static GfxResourceID legacy_genBuffer(void) {
	return Mem_TryAllocCleared(1, sizeof(legacy_buffer));
}

static void legacy_deleteBuffer(GfxResourceID id) {
	Mem_Free(id);
}

static void APIENTRY legacy_bindBuffer(GLenum target, GfxResourceID src) {
	legacy_buffer** buffer = legacy_GetBuffer(target);
	*buffer = (legacy_buffer*)src;
}

static void APIENTRY legacy_bufferData(GLenum target, cc_uintptr size, const GLvoid* data, GLenum usage) {
	legacy_buffer* buffer = *legacy_GetBuffer(target);
	Mem_Free(buffer->data);

	buffer->data = Mem_TryAlloc(size, 1);
	if (data) Mem_Copy(buffer->data, data, size);
}

static void APIENTRY legacy_bufferSubData(GLenum target, cc_uintptr offset, cc_uintptr size, const GLvoid* data) {
	legacy_buffer* buffer = *legacy_GetBuffer(target);
	Mem_Copy(buffer->data, data, size);
}


struct GL10Texture {
	int width, height;
	unsigned char* pixels;
};
static struct GL10Texture* gl10_tex;

static void gl10_bindTexture(GfxResourceID texID) {
	gl10_tex = (struct GL10Texture*)texID;
	if (gl10_tex && gl10_tex->pixels) {
		_glTexImage2D(GL_TEXTURE_2D, 0, 4, gl10_tex->width, gl10_tex->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, gl10_tex->pixels);
	} else {
		BitmapCol pixel = BITMAPCOLOR_WHITE;
		_glTexImage2D(GL_TEXTURE_2D, 0, 4, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &pixel);
	}
}

static void gl10_deleteTexture(GfxResourceID id) {
	struct GL10Texture* tex = (struct GL10Texture*)id;
	if (tex->pixels) Mem_Free(tex->pixels);
	if (tex) Mem_Free(tex);
}

static GfxResourceID gl10_genTexture(void) {
	return Mem_AllocCleared(1, sizeof(struct GL10Texture), "GL 1.0 texture");
}

static void APIENTRY gl10_texImage(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const GLvoid* pixels) {
	int i;
	gl10_tex->width  = width;
	gl10_tex->height = height;
	gl10_tex->pixels = Mem_Alloc(width * height, 4, "GL 1.0 pixels");

	ConvertRGBA(gl10_tex->pixels, pixels, width * height);
}

static void APIENTRY gl10_texSubImage(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const GLvoid* pixels) {
	/* TODO */
}

static void APIENTRY gl10_disableClientState(GLenum target) { }

static void APIENTRY gl10_enableClientState(GLenum target) { }

static cc_uint8* gl10_vb;
static void APIENTRY gl10_drawElements(GLenum mode, GLsizei count, GLenum type, const GLvoid* indices) {
	/* TODO */
	int i;
	_glBegin(GL_QUADS);
	count = (count * 4) / 6;

	if (gfx_format == VERTEX_FORMAT_TEXTURED) {
		struct VertexTextured* src = (struct VertexTextured*)gl10_vb;
		for (i = 0; i < count; i++, src++) 
		{
			_glColor4ub(PackedCol_R(src->Col), PackedCol_G(src->Col), PackedCol_B(src->Col), PackedCol_A(src->Col));
			_glTexCoord2f(src->U, src->V);
			_glVertex3f(src->x, src->y, src->z);
		}
	} else {
		struct VertexColoured* src = (struct VertexColoured*)gl10_vb;
		for (i = 0; i < count; i++, src++) 
		{
			_glColor4ub(PackedCol_R(src->Col), PackedCol_G(src->Col), PackedCol_B(src->Col), PackedCol_A(src->Col));
			_glVertex3f(src->x, src->y, src->z);
		}
	}

	_glEnd();
}
static void APIENTRY gl10_colorPointer(GLint size, GLenum type, GLsizei stride, GLpointer offset) {
}
static void APIENTRY gl10_texCoordPointer(GLint size, GLenum type, GLsizei stride, GLpointer offset) {
}
static void APIENTRY gl10_vertexPointer(GLint size, GLenum type, GLsizei stride, GLpointer offset) {
	gl10_vb = cur_vb->data + (cc_uintptr)offset;
}


static void APIENTRY gl11_drawElements(GLenum mode, GLsizei count, GLenum type, const GLvoid* indices) {
	_realDrawElements(mode, count, type, (cc_uintptr)indices + cur_ib->data);
}
static void APIENTRY gl11_colorPointer(GLint size, GLenum type, GLsizei stride, GLpointer offset) {
	_realColorPointer(size,    type, stride, (cc_uintptr)cur_vb->data + offset);
}
static void APIENTRY gl11_texCoordPointer(GLint size, GLenum type, GLsizei stride, GLpointer offset) {
	_realTexCoordPointer(size, type, stride, (cc_uintptr)cur_vb->data + offset);
}
static void APIENTRY gl11_vertexPointer(GLint size, GLenum type, GLsizei stride, GLpointer offset) {
	_realVertexPointer(size,   type, stride, (cc_uintptr)cur_vb->data + offset);
}


static void FallbackOpenGL(void) {
	Window_ShowDialog("Aviso de rendimiento",
		"Tu sistema solo soporta OpenGL 1.1\n" \
		"Esto suele pasar si no hay drivers graficos instalados\n\n" \
		"Por eso es probable que tengas muy bajo rendimiento");
	customMipmapsLevels = false;
		
	genBuffer        = legacy_genBuffer;
	delBuffer        = legacy_deleteBuffer;
	_glBindBuffer    = legacy_bindBuffer;
	_glBufferData    = legacy_bufferData;
	_glBufferSubData = legacy_bufferSubData;

	_realDrawElements    = _glDrawElements;    _realColorPointer  = _glColorPointer;
	_realTexCoordPointer = _glTexCoordPointer; _realVertexPointer = _glVertexPointer;

	_glDrawElements    = gl11_drawElements;    _glColorPointer  = gl11_colorPointer;
	_glTexCoordPointer = gl11_texCoordPointer; _glVertexPointer = gl11_vertexPointer;

	/* OpenGL 1.0 fallback support */
	if (_realDrawElements) return;
	Window_ShowDialog("Aviso de rendimiento", "Solo soporta OpenGL 1.0, espera un rendimiento pesimo");

	_glDrawElements    = gl10_drawElements;    _glColorPointer  = gl10_colorPointer;
	_glTexCoordPointer = gl10_texCoordPointer; _glVertexPointer = gl10_vertexPointer;

	setTexture        = gl10_bindTexture;
	genTexture        = gl10_genTexture;
	delTexture        = gl10_deleteTexture;
	_glTexImage2D     = gl10_texImage;
	_glTexSubImage2D  = gl10_texSubImage;

	_glDisableClientState = gl10_disableClientState;
	_glEnableClientState  = gl10_enableClientState;
}
#else
/* No point in even trying for other systems */
static void FallbackOpenGL(void) {
	Logger_FailToStart("Solo se soporta OpenGL 1.1.\n\n" \
		"Compila el juego con CC_BUILD_GL11, o pregunta en los foros de ClassiCube");
}
#endif

static void GLBackend_Init(void) {
#if defined CC_BUILD_SYMBIAN
	static const cc_string bgra_ext = String_FromConst("EXT_texture_format_BGRA8888");
	static const cc_string bgra_sym = String_FromConst("GL_IMG_texture_format_BGRA8888");
	cc_string extensions = String_FromReadonly((const char*)_glGetString(GL_EXTENSIONS));
	
	cc_bool has_ext_bgra = String_CaselessContains(&extensions, &bgra_ext);
	cc_bool has_sym_bgra = String_CaselessContains(&extensions, &bgra_sym);
	
	_glGenBuffers    = glGenBuffers;
	_glDeleteBuffers = glDeleteBuffers;
	_glBindBuffer    = glBindBuffer;
	_glBufferData    = glBufferData;
	_glBufferSubData = glBufferSubData;
	
	convert_rgba = PIXEL_FORMAT != GL_RGBA && !has_ext_bgra && !has_sym_bgra;
#else
	static const struct DynamicLibSym coreVboFuncs[] = {
		DynamicLib_ReqSym2("glBindBuffer",    glBindBuffer), DynamicLib_ReqSym2("glDeleteBuffers", glDeleteBuffers),
		DynamicLib_ReqSym2("glGenBuffers",    glGenBuffers), DynamicLib_ReqSym2("glBufferData",    glBufferData),
		DynamicLib_ReqSym2("glBufferSubData", glBufferSubData)
	};
	static const struct DynamicLibSym arbVboFuncs[] = {
		DynamicLib_ReqSym2("glBindBufferARB",    glBindBuffer), DynamicLib_ReqSym2("glDeleteBuffersARB", glDeleteBuffers),
		DynamicLib_ReqSym2("glGenBuffersARB",    glGenBuffers), DynamicLib_ReqSym2("glBufferDataARB",    glBufferData),
		DynamicLib_ReqSym2("glBufferSubDataARB", glBufferSubData)
	};

	static const cc_string vboExt  = String_FromConst("GL_ARB_vertex_buffer_object");
	static const cc_string bgraExt = String_FromConst("GL_EXT_bgra");
	cc_string extensions = String_FromReadonly((const char*)_glGetString(GL_EXTENSIONS));
	const GLubyte* ver   = _glGetString(GL_VERSION);

	/* Version string is always: x.y. (and whatever afterwards) */
	int major = ver[0] - '0', minor = ver[2] - '0';

	/* Supported in core since 1.5 */
	if (major > 1 || (major == 1 && minor >= 5)) {
		GLContext_GetAll(coreVboFuncs, Array_Elems(coreVboFuncs));
	} else if (String_CaselessContains(&extensions, &vboExt)) {
		GLContext_GetAll(arbVboFuncs,  Array_Elems(arbVboFuncs));
	} else {
		/* Some old IRIX cards don't support BGRA */
		convert_rgba = major == 1 && minor <= 1 && !String_CaselessContains(&extensions, &bgraExt);
		FallbackOpenGL();
	}
#endif
}
#endif