/* Stub. See tools/vmsstub/README. */
#ifndef STUB_DESCRIP_H
#define STUB_DESCRIP_H
#define DSC$K_DTYPE_T 14
#define DSC$K_CLASS_S 1
struct dsc$descriptor_s {
    unsigned short dsc$w_length;
    unsigned char  dsc$b_dtype;
    unsigned char  dsc$b_class;
    char          *dsc$a_pointer;
};
#define $DESCRIPTOR(name, string) \
    struct dsc$descriptor_s name = \
        { sizeof(string) - 1, DSC$K_DTYPE_T, DSC$K_CLASS_S, (char *)(string) }
#endif
