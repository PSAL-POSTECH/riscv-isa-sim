require_extension(EXT_ZFBFMIN);
require_fp;
softfloat_roundingMode = RM;
WRITE_FRD(bf16_to_f32(bf16(FRS1)));
set_fp_exceptions;
