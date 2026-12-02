/* the test platform's knobs and records (null_platform.c) */
extern int np_full;                     /* full screen, as pf_fullscreen last set it */
extern int np_w, np_h, np_redraws, np_open, np_feats, np_nsent;
extern float np_scale;
extern double np_now;
extern char np_sent[64][96], np_said[256];
extern char np_mirror[4096];
extern char np_host[64], np_classic_fb[64], np_terms_fb[64];   /* pf_param("host"), ("classic_fallback") and ("terms_fallback"), or nothing */
extern char np_classic[64], np_terms[64], np_url[200];    /* the classic pages' address the platform gives, and the last address opened */
extern char np_detail[16], np_large[16], np_stay[16];   /* what the platform suggests for pf_param("detail"), ("large") and ("stay"), or nothing */
extern int np_keep;
extern int np_cursor;           /* the shape the core last asked the platform for (PF_CUR_) */
