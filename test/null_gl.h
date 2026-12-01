/* what the test GL counted (null_gl.c) */
extern int gl_calls, gl_draws, gl_textures, gl_errors, gl_depth[3];
extern int gl_max_texture, gl_oom_above, gl_oom_count;
/* the uploads that carried pixels: sub is 1 for a part of a texture, bpp the bytes a texel of the pixels given (4 RGBA, 1 coverage),
 * bits the texture's internal format (32, 16, 8 or 4 bits a texel; 16 and 4 for a part, whatever the texture holds) */
typedef struct { int sub, w, h, bpp, bits; } gl_upload;
#define GL_UP_MAX 4096
extern gl_upload gl_up[GL_UP_MAX];
extern int gl_nup, gl_up_total, gl_misaligned;
void gl_up_clear(void);
