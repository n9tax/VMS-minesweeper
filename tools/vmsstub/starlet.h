/* Stub. See tools/vmsstub/README. */
#ifndef STUB_STARLET_H
#define STUB_STARLET_H
int sys$assign(void *devnam, unsigned short *chan, int acmode, void *mbxnam);
int sys$dassgn(unsigned short chan);
int sys$qiow(unsigned int efn, unsigned short chan, unsigned int func,
             void *iosb, void *astadr, long astprm, ...);
int sys$gettim(void *timadr);
#endif
